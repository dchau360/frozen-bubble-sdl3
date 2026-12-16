#!/usr/bin/env python3
"""What the Discord join-alert relay is allowed to put in a channel.

The companion to server_discordalert_test.py, which covers the other side of
the same pipe: that one drives the real fb-server and checks the datagram it
emits, this one takes the datagram apart and checks the message built from
it. Neither substitutes for the other -- a correct datagram formatted into a
hostile message is still a hostile message.

Two fields reach the message, and both arrive from outside the relay's trust
boundary. That boundary moved outward twice: first when one webhook could be
shared with other server operators (see server/discord-relay/README.md), and
again when the game itself started advertising the channel to players, which
is what took the location out of the message entirely.

  nick        a player types it. fb-server's is_nick_ok() allows only
              [A-Za-z0-9_-]{1,10}, but the relay does not get to assume the
              sender is an unmodified fb-server.
  servername  whoever runs that server sets it. net_servername() imposes no
              charset rule whatsoever, so in a shared-channel setup this is
              somebody else's free-form config landing in your channel.

The case that actually matters below is link injection: unescaped "[" and
"(" let a display string render as [innocent text](somewhere-else), which is
the difference between a defaced alert and a working phishing lure.
"""

import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent /
                       "server" / "discord-relay"))

import relay  # noqa: E402


class BuildMessageTest(unittest.TestCase):
    def test_ordinary_join_reads_naturally(self):
        msg = relay.build_message("alice", "fb.example.org")
        self.assertEqual(msg, "🔔 **alice** joined **fb.example.org**")

    def test_hostile_servername_cannot_inject_a_link(self):
        # The one that matters: a server named so its alert renders as a
        # plain-looking link to somewhere else entirely.
        msg = relay.build_message(
            "alice", "[totally fine](https://evil.example/steal)")
        self.assertNotIn("](https://evil.example/steal)", msg)
        self.assertIn("\\[", msg)
        self.assertIn("\\(", msg)

    def test_hostile_nick_cannot_inject_a_link(self):
        # Same check on the field fb-server does constrain, because the relay
        # is not entitled to assume the sender is an unmodified fb-server.
        msg = relay.build_message(
            "[click here](https://evil.example)", "fb.example.org")
        self.assertNotIn("](https://evil.example)", msg)

    def test_mention_text_is_escaped_and_never_requested(self):
        # Two independent guards, asserted independently: the text is escaped
        # so it does not render as a mention, and the payload separately
        # refuses to deliver any mention at all (see PayloadTest).
        msg = relay.build_message("alice", "@everyone free bubbles")
        self.assertIn("@everyone", msg)          # still readable as text
        self.assertNotIn("|", msg)               # no markup smuggled through

    def test_newline_cannot_forge_a_second_alert(self):
        msg = relay.build_message(
            "alice", "real\n🔔 **admin** joined **your-bank**")
        self.assertNotIn("\n", msg)

    def test_long_servername_cannot_crowd_out_the_line(self):
        msg = relay.build_message("alice", "A" * 500)
        self.assertLessEqual(len(msg), relay.MAX_DISCORD_CONTENT)
        self.assertNotIn("A" * (relay.MAX_DISPLAY + 1), msg)

    def test_truncation_never_leaves_a_dangling_escape(self):
        # Truncating after escaping could cut between a backslash and the
        # character it escapes, which would then escape whatever followed.
        msg = relay.build_message("alice", "*" * (relay.MAX_DISPLAY + 20))
        self.assertFalse(msg.endswith("\\"))


class BuildResultMessageTest(unittest.TestCase):
    """Round-end alerts. Same trust boundary as BuildMessageTest, plus one
    more: winner is not validated against is_nick_ok() on the server side at
    all (unlike nick, which at least started out constrained), since it's
    lifted straight from a client's 'F' payload -- see game.c's comment on
    process_msg_prio_'s sniff. roster, by contrast, is fb-server's own
    bookkeeping and could not have been forged the same way."""

    # wins_csv is "" and victories_limit is 0 in every test below that isn't
    # specifically about the win-count chart -- _build_win_chart() treats an
    # empty/mismatched wins_csv as "nothing to chart yet" (see WinChartTest),
    # so this keeps every exact-message assertion here unaffected by the
    # chart feature.

    def test_win_reads_naturally(self):
        msg = relay.build_result_message(1, 0, "alice", "alice,bob", "", 0, "fb.example.org")
        self.assertEqual(
            msg,
            "Round 1 — 🏆 **alice** won (Classic) on **fb.example.org** — alice, bob")

    def test_draw_reads_naturally(self):
        msg = relay.build_result_message(1, 3, "", "alice,bob", "", 0, "fb.example.org")
        self.assertEqual(
            msg, "Round 1 — 🤝 Draw (Timed) on **fb.example.org** — alice, bob")

    def test_round_number_labels_the_right_round(self):
        msg = relay.build_result_message(4, 0, "alice", "alice,bob", "", 0, "s")
        self.assertTrue(msg.startswith("Round 4 — "))

    def test_zero_round_number_omits_the_label(self):
        # handle_datagram falls back to 0 for an unparseable round field --
        # this must degrade to no label, not print "Round 0".
        msg = relay.build_result_message(0, 0, "alice", "alice,bob", "", 0, "s")
        self.assertNotIn("Round", msg)

    def test_every_mode_number_maps_to_its_name(self):
        names = {0: "Classic", 1: "Clear", 2: "Race", 3: "Timed"}
        for mode, name in names.items():
            msg = relay.build_result_message(1, mode, "alice", "alice", "", 0, "s")
            self.assertIn(f"({name})", msg)

    def test_unrecognized_mode_number_labels_nothing(self):
        # A value this relay predates or simply garbage (int parse of a
        # malformed field falls back to -1) must not crash or guess.
        msg = relay.build_result_message(1, -1, "alice", "alice", "", 0, "s")
        self.assertNotIn("(", msg)
        msg = relay.build_result_message(1, 99, "alice", "alice", "", 0, "s")
        self.assertNotIn("(", msg)

    def test_hostile_winner_cannot_inject_a_link(self):
        # The field with no is_nick_ok() backing it at all on the server
        # side -- exactly the one a modified client would target.
        msg = relay.build_result_message(
            1, 0, "[click here](https://evil.example)", "alice", "", 0, "s")
        self.assertNotIn("](https://evil.example)", msg)

    def test_hostile_roster_name_cannot_inject_a_link(self):
        msg = relay.build_result_message(
            1, 0, "alice", "alice,[click here](https://evil.example)", "", 0, "s")
        self.assertNotIn("](https://evil.example)", msg)

    def test_hostile_servername_cannot_inject_a_link(self):
        msg = relay.build_result_message(
            1, 0, "alice", "alice,bob", "", 0,
            "[totally fine](https://evil.example/steal)")
        self.assertNotIn("](https://evil.example/steal)", msg)

    def test_newline_cannot_forge_a_second_alert(self):
        msg = relay.build_result_message(
            1, 0, "real\n🏆 **admin** won on **your-bank**", "alice", "", 0, "s")
        self.assertNotIn("\n", msg)

    def test_long_roster_cannot_blow_past_discords_own_limit(self):
        huge_roster = ",".join(f"p{i}" for i in range(500))
        msg = relay.build_result_message(1, 0, "alice", huge_roster, "", 0, "s")
        self.assertLessEqual(len(msg), relay.MAX_DISCORD_CONTENT)

    def test_win_count_chart_is_appended_when_someone_has_won(self):
        msg = relay.build_result_message(2, 0, "alice", "alice,bob", "3,1", 0, "s")
        self.assertIn("```", msg)
        self.assertIn("alice", msg)
        self.assertIn("█", msg)

    def test_no_chart_on_an_all_zero_tally(self):
        # Round 1: nobody has won a round yet -- a wall of empty bars carries
        # no information, so no chart block at all rather than one full of
        # "░" and zeroes.
        msg = relay.build_result_message(1, 0, "", "alice,bob", "0,0", 0, "s")
        self.assertNotIn("```", msg)

    def test_victories_limit_labels_the_chart_first_to_n(self):
        msg = relay.build_result_message(3, 0, "alice", "alice,bob", "3,1", 5, "s")
        self.assertIn("First to 5", msg)
        self.assertIn("3/5", msg)
        self.assertIn("1/5", msg)


class WinChartTest(unittest.TestCase):
    """_build_win_chart() in isolation -- the monospace bar chart appended
    under a round-result message (see BuildResultMessageTest's own chart
    tests for that integration point)."""

    def test_leader_sorts_first_and_bars_scale_to_the_leader(self):
        chart = relay._build_win_chart("alice,bob", "1,4")
        lines = [l for l in chart.split("\n") if l and "`" not in l]
        self.assertTrue(lines[0].startswith("bob"), "bob (4 wins) leads")
        self.assertIn("█" * relay._CHART_WIDTH, lines[0], "the leader's bar is full")

    def test_empty_wins_csv_yields_no_chart(self):
        # The field a pre-upgrade fb-server (or a malformed datagram) would
        # leave blank -- degrade to nothing rather than crash on int("").
        self.assertEqual(relay._build_win_chart("alice,bob", ""), "")

    def test_mismatched_roster_and_wins_length_yields_no_chart(self):
        self.assertEqual(relay._build_win_chart("alice,bob,carol", "1,2"), "")

    def test_unparsable_wins_entry_yields_no_chart(self):
        self.assertEqual(relay._build_win_chart("alice,bob", "1,not-a-number"), "")

    def test_all_zero_wins_yields_no_chart(self):
        self.assertEqual(relay._build_win_chart("alice,bob", "0,0"), "")

    def test_all_zero_wins_yields_no_chart_even_with_a_limit_set(self):
        # A "First to 5" header with nothing but empty bars underneath is
        # still a wall of empty bars -- the omission rule doesn't relax just
        # because a target exists.
        self.assertEqual(relay._build_win_chart("alice,bob", "0,0", victories_limit=5), "")

    def test_single_player_yields_no_chart(self):
        # A "leaderboard" of one name is not a chart.
        self.assertEqual(relay._build_win_chart("alice", "3"), "")

    def test_hostile_name_in_roster_is_escaped(self):
        chart = relay._build_win_chart(
            "alice,[click here](https://evil.example)", "1,2")
        self.assertNotIn("](https://evil.example)", chart)

    def test_tie_keeps_roster_order(self):
        chart = relay._build_win_chart("alice,bob", "2,2")
        lines = [l for l in chart.split("\n") if l and "`" not in l]
        self.assertTrue(lines[0].startswith("alice"))
        self.assertTrue(lines[1].startswith("bob"))

    def test_victories_limit_scales_bars_against_the_target_not_the_leader(self):
        # bob leads 1-0, but with a limit of 4 nobody's bar should read as
        # "full" -- full means reaching the limit, not merely being ahead.
        chart = relay._build_win_chart("alice,bob", "0,1", victories_limit=4)
        lines = [l for l in chart.split("\n") if l and "`" not in l and "First to" not in l]
        for line in lines:
            self.assertNotIn("█" * relay._CHART_WIDTH, line)

    def test_victories_limit_header_and_fraction_labels(self):
        chart = relay._build_win_chart("alice,bob", "3,1", victories_limit=5)
        self.assertIn("First to 5", chart)
        self.assertIn("3/5", chart)
        self.assertIn("1/5", chart)

    def test_reaching_the_limit_fills_the_bar_exactly(self):
        chart = relay._build_win_chart("alice,bob", "5,2", victories_limit=5)
        lines = [l for l in chart.split("\n") if l.startswith("alice")]
        self.assertIn("█" * relay._CHART_WIDTH, lines[0])
        self.assertIn("5/5", lines[0])

    def test_count_above_limit_clamps_the_bar_instead_of_overflowing(self):
        # Only reachable if VICTORIESLIMIT is lowered mid-room, but the bar
        # must still render sanely rather than exceeding _CHART_WIDTH.
        chart = relay._build_win_chart("alice,bob", "7,1", victories_limit=5)
        lines = [l for l in chart.split("\n") if l.startswith("alice")]
        self.assertIn("█" * relay._CHART_WIDTH, lines[0])
        self.assertNotIn("█" * (relay._CHART_WIDTH + 1), lines[0])
        self.assertIn("7/5", lines[0])

    def test_zero_victories_limit_is_the_same_as_unset(self):
        with_zero = relay._build_win_chart("alice,bob", "3,1", victories_limit=0)
        without = relay._build_win_chart("alice,bob", "3,1")
        self.assertEqual(with_zero, without)

    def test_unparsable_victories_limit_falls_back_to_leader_relative(self):
        chart = relay._build_win_chart("alice,bob", "3,1", victories_limit="not-a-number")
        self.assertNotIn("First to", chart)


class PoppedCsvOkTest(unittest.TestCase):
    """_popped_csv_ok() in isolation -- the shape check handle_datagram uses
    to tell a new-format RESULT datagram's popped field from an old-format
    datagram's servername landing in the same column (see _tag_csv_ok's own
    docstring for why this disambiguation is needed at all)."""

    def test_empty_field_is_ok(self):
        self.assertTrue(relay._popped_csv_ok(""))

    def test_plain_digit_elements_are_ok(self):
        self.assertTrue(relay._popped_csv_ok("12,0,104"))

    def test_a_mix_of_empty_and_digit_elements_is_ok(self):
        self.assertTrue(relay._popped_csv_ok("12,,5"))

    def test_a_flagged_element_is_ok(self):
        self.assertTrue(relay._popped_csv_ok("120!"))
        self.assertTrue(relay._popped_csv_ok("12,120!,0"))

    def test_a_bare_exclamation_point_is_not_ok(self):
        self.assertFalse(relay._popped_csv_ok("!"))

    def test_a_non_digit_element_is_not_ok(self):
        self.assertFalse(relay._popped_csv_ok("alice"))

    def test_a_server_name_shaped_field_is_not_ok(self):
        # The actual disambiguation case: an old-format datagram's servername
        # landing in this column must not pass as a popped CSV.
        self.assertFalse(relay._popped_csv_ok("fb.example.org"))

    def test_a_negative_number_is_not_ok(self):
        # game.c clamps to >= 0 before this ever reaches the wire, so a '-'
        # here is not a shape _popped_csv_ok should recognize.
        self.assertFalse(relay._popped_csv_ok("-5"))

    def test_a_decimal_is_not_ok(self):
        self.assertFalse(relay._popped_csv_ok("1.5"))

    def test_double_flag_is_not_ok(self):
        self.assertFalse(relay._popped_csv_ok("12!!"))


class PopChartTest(unittest.TestCase):
    """_build_pop_chart() in isolation -- the monospace bubbles-popped bar
    chart appended under a round-result message (see BadgeTest/CountryFlagTest
    for the equivalent roster-badge integration points, and WinChartTest for
    the sibling chart this one is modeled on)."""

    def test_most_popped_sorts_first_and_bar_scales_to_the_peak(self):
        chart = relay._build_pop_chart("alice,bob", "10,25")
        lines = [l for l in chart.split("\n") if l and "`" not in l]
        self.assertTrue(lines[0].startswith("bob"), "bob (25 popped) leads")
        self.assertIn("█" * relay._CHART_WIDTH, lines[0], "the leader's bar is full")

    def test_flagged_value_gets_a_star_label_and_a_footnote(self):
        chart = relay._build_pop_chart("alice,bob", "10,50!")
        self.assertIn("50*", chart)
        self.assertIn("capped", chart)

    def test_unflagged_values_get_no_footnote(self):
        chart = relay._build_pop_chart("alice,bob", "10,25")
        self.assertNotIn("capped", chart)
        self.assertNotIn("*", chart)

    def test_unreported_seat_renders_as_a_dash_not_a_zero_bar(self):
        chart = relay._build_pop_chart("alice,bob", "10,")
        lines = [l for l in chart.split("\n") if l and "`" not in l]
        bob_line = [l for l in lines if l.startswith("bob")][0]
        self.assertIn("--", bob_line)
        self.assertNotIn("0", bob_line)

    def test_mismatched_roster_and_popped_length_yields_no_chart(self):
        self.assertEqual(relay._build_pop_chart("alice,bob,carol", "10,5"), "")

    def test_unparsable_popped_entry_yields_no_chart(self):
        self.assertEqual(relay._build_pop_chart("alice,bob", "10,not-a-number"), "")

    def test_all_unreported_yields_no_chart(self):
        self.assertEqual(relay._build_pop_chart("alice,bob", ","), "")

    def test_empty_popped_csv_yields_no_chart(self):
        # The field a pre-1.6 fb-server would leave off entirely.
        self.assertEqual(relay._build_pop_chart("alice,bob", ""), "")

    def test_all_zero_popped_yields_no_chart(self):
        self.assertEqual(relay._build_pop_chart("alice,bob", "0,0"), "")

    def test_single_player_can_still_chart(self):
        # Unlike win charts (a "leaderboard" of one is meaningless), a solo
        # round's own pop count is still worth showing.
        chart = relay._build_pop_chart("alice", "12")
        self.assertNotEqual(chart, "")
        self.assertIn("alice", chart)

    def test_hostile_name_in_roster_is_escaped(self):
        chart = relay._build_pop_chart(
            "alice,[click here](https://evil.example)", "10,25")
        self.assertNotIn("](https://evil.example)", chart)


class BuildMatchMessageTest(unittest.TestCase):
    """Match-over alerts: the champion who just reached the room's
    VICTORIESLIMIT. Same trust boundary as BuildResultMessageTest's winner
    field -- champion is lifted straight from a client's 'F' payload too."""

    def test_win_reads_naturally(self):
        msg = relay.build_match_message(2, 0, "alice", "fb.example.org")
        self.assertEqual(
            msg,
            "🏁 **alice** wins the match with 2 round wins (Classic) "
            "on **fb.example.org**!")

    def test_singular_win_is_not_pluralized(self):
        msg = relay.build_match_message(1, 0, "alice", "s")
        self.assertIn("1 round win ", msg)
        self.assertNotIn("1 round wins", msg)

    def test_unrecognized_mode_number_labels_nothing(self):
        msg = relay.build_match_message(2, -1, "alice", "s")
        self.assertNotIn("(", msg)

    def test_hostile_champion_cannot_inject_a_link(self):
        msg = relay.build_match_message(
            2, 0, "[click here](https://evil.example)", "s")
        self.assertNotIn("](https://evil.example)", msg)

    def test_hostile_servername_cannot_inject_a_link(self):
        msg = relay.build_match_message(
            2, 0, "alice", "[totally fine](https://evil.example/steal)")
        self.assertNotIn("](https://evil.example/steal)", msg)

    def test_newline_cannot_forge_a_second_alert(self):
        msg = relay.build_match_message(
            2, 0, "real\n🏁 **admin** wins the match", "s")
        self.assertNotIn("\n", msg)


class ResultDatagramDispatchTest(unittest.TestCase):
    """handle_datagram() routes by the leading type name -- these pin that
    routing end to end, the way NoLocationLeakTest's own datagram test does
    for JOIN, rather than only exercising build_result_message() directly."""

    def _captured_line(self, datagram):
        import asyncio
        captured = []
        original = relay.log.info
        relay.log.info = lambda fmt, *a: captured.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(datagram, ""))
        finally:
            relay.log.info = original
        return captured

    def test_result_datagram_posts_the_result_message(self):
        captured = self._captured_line(
            b"RESULT|42|3|0|alice|alice,bob|3,1|0|fb.example.org")
        self.assertEqual(len(captured), 1)
        self.assertIn("Round 3", captured[0])
        self.assertIn("**alice**", captured[0])
        self.assertIn("(Classic)", captured[0])
        self.assertIn("fb.example.org", captured[0])
        self.assertIn("```", captured[0], "wins is non-empty, so the chart should append")

    def test_draw_datagram_posts_without_a_winner_field(self):
        captured = self._captured_line(
            b"RESULT|42|5|1|" + b"|alice,bob|0,0|0|fb.example.org")
        self.assertEqual(len(captured), 1)
        self.assertIn("Draw", captured[0])

    def test_non_integer_game_id_still_posts_flat(self):
        # game_id only matters for thread grouping (see
        # ResultThreadingTest) -- a malformed one must not sink the alert
        # itself, since that would silence a real round-end over a
        # threading key alone.
        captured = self._captured_line(
            b"RESULT|not-a-number|3|0|alice|alice,bob|1,0|0|fb.example.org")
        self.assertEqual(len(captured), 1)
        self.assertIn("**alice**", captured[0])

    def test_non_integer_round_number_still_posts_flat(self):
        # Same reasoning as game_id above: round is a display label only,
        # so a malformed one must not sink the alert itself.
        captured = self._captured_line(
            b"RESULT|42|not-a-number|0|alice|alice,bob|1,0|0|fb.example.org")
        self.assertEqual(len(captured), 1)
        self.assertIn("**alice**", captured[0])
        self.assertNotIn("Round", captured[0])

    def test_old_five_field_format_is_now_malformed(self):
        # Pins the original game_id wire-format change: a RESULT datagram
        # from a fb-server built before game_id existed must not be
        # silently misparsed (e.g. reading roster as game_id) -- it should
        # be dropped and logged, same as any other malformed datagram.
        import asyncio
        warned = []
        original = relay.log.warning
        relay.log.warning = lambda fmt, *a: warned.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(
                b"RESULT|0|alice|alice,bob|fb.example.org", ""))
        finally:
            relay.log.warning = original
        self.assertEqual(len(warned), 1)

    def test_pre_round_number_six_field_format_is_now_malformed(self):
        # Same pin as above, for the round_number wire-format change: a
        # RESULT datagram from a fb-server built before round_number
        # existed (game_id, mode, winner, roster, servername -- no round)
        # must not be silently misparsed either.
        import asyncio
        warned = []
        original = relay.log.warning
        relay.log.warning = lambda fmt, *a: warned.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(
                b"RESULT|42|0|alice|alice,bob|fb.example.org", ""))
        finally:
            relay.log.warning = original
        self.assertEqual(len(warned), 1)

    def test_pre_wins_seven_field_format_is_now_malformed(self):
        # Same pin as the two above, for the wins-csv wire-format change: a
        # RESULT datagram from a fb-server built before wins existed
        # (game_id, round, mode, winner, roster, servername -- no wins) must
        # not be silently misparsed as roster swallowing the wins field, or
        # wins swallowing servername.
        import asyncio
        warned = []
        original = relay.log.warning
        relay.log.warning = lambda fmt, *a: warned.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(
                b"RESULT|42|3|0|alice|alice,bob|fb.example.org", ""))
        finally:
            relay.log.warning = original
        self.assertEqual(len(warned), 1)

    def test_pre_victories_limit_eight_field_format_is_now_malformed(self):
        # Same pin as the three above, for the victories_limit wire-format
        # change: a RESULT datagram from a fb-server built before
        # victories_limit existed (game_id, round, mode, winner, roster,
        # wins, servername -- no limit) must not be silently misparsed as
        # wins swallowing the limit field, or the limit swallowing
        # servername.
        import asyncio
        warned = []
        original = relay.log.warning
        relay.log.warning = lambda fmt, *a: warned.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(
                b"RESULT|42|3|0|alice|alice,bob|3,1|fb.example.org", ""))
        finally:
            relay.log.warning = original
        self.assertEqual(len(warned), 1)

    def test_unknown_type_name_is_dropped_not_guessed_at(self):
        import asyncio
        warned = []
        original = relay.log.warning
        relay.log.warning = lambda fmt, *a: warned.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(b"DEPARTED|alice|s", ""))
        finally:
            relay.log.warning = original
        self.assertEqual(len(warned), 1)

    def test_full_datagram_threads_popped_csv_through_to_the_pop_chart(self):
        # The newest, full-width RESULT shape: game_id, round, mode, winner,
        # roster, wins, victories_limit, platforms, inputs, countries,
        # popped, servername -- 12 fields after "RESULT|".
        captured = self._captured_line(
            b"RESULT|7|2|0|alice|alice,bob|3,1|0|W,L|M,K|US,JP|50,20|fb.example.org")
        self.assertEqual(len(captured), 1)
        self.assertIn("Bubbles popped", captured[0])
        self.assertIn("50", captured[0])
        self.assertIn("20", captured[0])

    def test_duration_field_shows_right_after_the_round_number(self):
        captured = self._captured_line(
            b"RESULT|7|2|0|alice|alice,bob|3,1|0|W,L|M,K|US,JP|50,20|61|fb.example.org")
        self.assertEqual(len(captured), 1)
        self.assertIn("Round 2 · 1:01 — ", captured[0])
        self.assertIn("fb.example.org", captured[0])
        self.assertIn("Bubbles popped", captured[0])

    def test_zero_duration_omits_the_time(self):
        captured = self._captured_line(
            b"RESULT|7|2|0|alice|alice,bob|3,1|0|W,L|M,K|US,JP|50,20|0|fb.example.org")
        self.assertIn("Round 2 — ", captured[0])
        self.assertNotIn("0:00", captured[0])

    def test_pre_duration_datagram_still_parses_without_a_time(self):
        captured = self._captured_line(
            b"RESULT|7|2|0|alice|alice,bob|3,1|0|W,L|M,K|US,JP|50,20|fb.example.org")
        self.assertIn("Round 2 — ", captured[0])
        self.assertIn("fb.example.org", captured[0])

    def test_duration_formatting(self):
        self.assertEqual(relay._format_duration(5), "0:05")
        self.assertEqual(relay._format_duration(61), "1:01")
        self.assertEqual(relay._format_duration(3725), "1:02:05")

    def test_clamped_popped_field_shows_the_asterisk_and_footnote(self):
        captured = self._captured_line(
            b"RESULT|7|2|0|alice|alice,bob|3,1|0|W,L|M,K|US,JP|50!,20|fb.example.org")
        self.assertEqual(len(captured), 1)
        self.assertIn("50*", captured[0])
        self.assertIn("capped", captured[0])


class MatchDatagramDispatchTest(unittest.TestCase):
    """handle_datagram() routing for MATCH, mirroring
    ResultDatagramDispatchTest above."""

    def _captured_line(self, datagram):
        import asyncio
        captured = []
        original = relay.log.info
        relay.log.info = lambda fmt, *a: captured.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(datagram, ""))
        finally:
            relay.log.info = original
        return captured

    def test_match_datagram_posts_the_match_message(self):
        captured = self._captured_line(b"MATCH|42|2|0|alice|fb.example.org")
        self.assertEqual(len(captured), 1)
        self.assertIn("**alice**", captured[0])
        self.assertIn("wins the match", captured[0])
        self.assertIn("(Classic)", captured[0])
        self.assertIn("fb.example.org", captured[0])

    def test_non_integer_game_id_still_posts_flat(self):
        captured = self._captured_line(
            b"MATCH|not-a-number|2|0|alice|fb.example.org")
        self.assertEqual(len(captured), 1)
        self.assertIn("**alice**", captured[0])

    def test_malformed_match_datagram_is_dropped(self):
        import asyncio
        warned = []
        original = relay.log.warning
        relay.log.warning = lambda fmt, *a: warned.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(b"MATCH|42|2|alice", ""))
        finally:
            relay.log.warning = original
        self.assertEqual(len(warned), 1)


class NoLocationLeakTest(unittest.TestCase):
    """The message is nick and servername, and nothing else.

    The game now advertises this channel to players from the NET GAME list
    and the lobby ("Join our Discord"), so its audience is no longer the
    operator and a couple of moderators -- it is anyone who took up the
    offer. A joining player's IP was never posted; their approximate location
    used to be, and stopped when that changed. These pin both, because the
    datagram still carries both and re-interpolating one is a two-word edit.
    """

    def test_build_message_takes_no_location_argument(self):
        # The signature itself is the guard: geoloc cannot be posted by
        # accident if build_message is never handed it.
        with self.assertRaises(TypeError):
            relay.build_message("alice", "fb.example.org", "37.77:-122.42")

    def test_no_ip_reaches_the_message(self):
        msg = relay.build_message("alice", "fb.example.org")
        self.assertNotIn("203.0.113", msg)

    def test_no_url_of_any_kind_reaches_the_message(self):
        # Broader than "no maps link": with the location gone there is no
        # legitimate URL left in an alert at all, so any "://" is a leak.
        msg = relay.build_message("alice", "fb.example.org")
        self.assertNotIn("://", msg)
        self.assertNotIn("maps", msg)

    def test_datagram_with_a_location_still_posts_without_it(self):
        # End to end from the wire format, since build_message's signature
        # only proves the caller could not pass it -- this proves the caller
        # does not.
        import asyncio
        captured = []

        original = relay.log.info
        relay.log.info = lambda fmt, *a: captured.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(
                b"JOIN|alice|203.0.113.7|37.77:-122.42|fb.example.org", ""))
        finally:
            relay.log.info = original

        self.assertEqual(len(captured), 1)
        line = captured[0]
        self.assertIn("**alice**", line)
        self.assertIn("**fb.example.org**", line)
        self.assertNotIn("37.77", line)
        self.assertNotIn("203.0.113.7", line)
        self.assertNotIn("://", line)


class ServerNameOverrideTest(unittest.TestCase):
    """DISCORD_SERVER_NAME lets an operator show a full name in Discord that
    fb-server's own -n could never carry (12 chars, [a-zA-Z0-9.-] only)."""

    def _posted_line(self, datagram):
        import asyncio
        captured = []
        original = relay.log.info
        relay.log.info = lambda fmt, *a: captured.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(datagram, ""))
        finally:
            relay.log.info = original
        self.assertEqual(len(captured), 1)
        return captured[0]

    def test_unset_uses_whatever_fb_server_sent(self):
        self.assertEqual(relay.DISCORD_SERVER_NAME, "")
        line = self._posted_line(b"JOIN|alice|203.0.113.7||servequake")
        self.assertIn("**servequake**", line)

    def test_set_overrides_the_datagram_servername(self):
        original = relay.DISCORD_SERVER_NAME
        relay.DISCORD_SERVER_NAME = "fb.servequake.com"
        try:
            line = self._posted_line(b"JOIN|alice|203.0.113.7||servequake")
        finally:
            relay.DISCORD_SERVER_NAME = original
        self.assertIn("**fb.servequake.com**", line)
        self.assertNotIn("**servequake**", line)

    def test_applies_to_result_alerts_too(self):
        # Not just JOIN -- the override is a display setting for everything
        # this relay posts, not something to redo per message type.
        original = relay.DISCORD_SERVER_NAME
        relay.DISCORD_SERVER_NAME = "fb.servequake.com"
        try:
            line = self._posted_line(b"RESULT|42|1|0|alice|alice,bob|1,0|0|servequake")
        finally:
            relay.DISCORD_SERVER_NAME = original
        self.assertIn("**fb.servequake.com**", line)

    def test_applies_to_match_alerts_too(self):
        original = relay.DISCORD_SERVER_NAME
        relay.DISCORD_SERVER_NAME = "fb.servequake.com"
        try:
            line = self._posted_line(b"MATCH|42|2|0|alice|servequake")
        finally:
            relay.DISCORD_SERVER_NAME = original
        self.assertIn("**fb.servequake.com**", line)


class ResultThreadingTest(unittest.TestCase):
    """Round-result alerts thread per room when DISCORD_BOT_TOKEN and
    DISCORD_CHANNEL_ID are both set (see "Round-result threading" in the
    module docstring) -- otherwise they post flat via the webhook, exactly
    as every alert did before this feature existed. Mocks
    relay._bot_request_sync itself rather than urlopen: PayloadTest already
    covers the shared HTTPS-request plumbing (headers, JSON body), so this
    only needs to pin which channel/thread each call targets and in what
    order, not how the request gets built."""

    def setUp(self):
        self._orig_token = relay.DISCORD_BOT_TOKEN
        self._orig_channel = relay.DISCORD_CHANNEL_ID
        self._orig_threads = dict(relay._room_threads)
        relay._room_threads.clear()

    def tearDown(self):
        relay.DISCORD_BOT_TOKEN = self._orig_token
        relay.DISCORD_CHANNEL_ID = self._orig_channel
        relay._room_threads.clear()
        relay._room_threads.update(self._orig_threads)

    def _enable_bot_mode(self):
        relay.DISCORD_BOT_TOKEN = "test-token"
        relay.DISCORD_CHANNEL_ID = "999"

    def _fake_bot_request(self, calls, responses):
        def fake(method, path, body):
            calls.append((method, path, body))
            return responses.pop(0)
        return fake

    def _captured_info(self, datagram):
        import asyncio
        captured = []
        original = relay.log.info
        relay.log.info = lambda fmt, *a: captured.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(datagram, ""))
        finally:
            relay.log.info = original
        return captured

    def test_without_bot_config_posts_flat_via_webhook(self):
        # Bot vars both unset (the default): unchanged from before this
        # feature existed. Stub mode here, but the same branch applies to a
        # real DISCORD_WEBHOOK_URL.
        captured = self._captured_info(b"RESULT|1|1|0|alice|alice,bob|1,0|0|s")
        self.assertEqual(len(captured), 1)
        self.assertIn("[stub] would post", captured[0])
        self.assertNotIn("threaded", captured[0])

    def test_only_one_bot_variable_set_falls_back_to_flat(self):
        relay.DISCORD_BOT_TOKEN = "test-token"
        relay.DISCORD_CHANNEL_ID = ""
        captured = self._captured_info(b"RESULT|1|1|0|alice|alice,bob|1,0|0|s")
        self.assertIn("[stub] would post", captured[0])

    def test_first_result_for_a_room_creates_a_thread(self):
        self._enable_bot_mode()
        calls = []
        original = relay._bot_request_sync
        relay._bot_request_sync = self._fake_bot_request(
            calls, [{"id": "111"}, {"id": "222"}])
        try:
            captured = self._captured_info(b"RESULT|7|1|0|alice|alice,bob|1,0|0|s")
        finally:
            relay._bot_request_sync = original

        self.assertIn("threaded", captured[0])
        self.assertEqual(len(calls), 2)
        method, path, body = calls[0]
        self.assertEqual(method, "POST")
        self.assertEqual(path, "/channels/999/messages")
        self.assertIn("alice", body["content"])
        method, path, body = calls[1]
        self.assertEqual(method, "POST")
        self.assertEqual(path, "/channels/999/messages/111/threads")
        self.assertEqual(body["name"], "alice")  # roster's first entry
        self.assertEqual(relay._room_threads[7], "222")

    def test_second_result_for_the_same_room_posts_into_the_cached_thread(self):
        self._enable_bot_mode()
        relay._room_threads[7] = "222"
        calls = []
        original = relay._bot_request_sync
        relay._bot_request_sync = self._fake_bot_request(calls, [{}])
        try:
            self._captured_info(b"RESULT|7|2|0|bob|alice,bob|1,1|0|s")
        finally:
            relay._bot_request_sync = original

        self.assertEqual(len(calls), 1, "second round must not open a second thread")
        method, path, _body = calls[0]
        self.assertEqual(path, "/channels/222/messages")

    def test_different_rooms_get_different_threads(self):
        self._enable_bot_mode()
        relay._room_threads[7] = "222"
        original = relay._bot_request_sync
        relay._bot_request_sync = self._fake_bot_request(
            [], [{"id": "333"}, {"id": "444"}])
        try:
            self._captured_info(b"RESULT|9|1|0|carol|carol,dave|1,0|0|s")
        finally:
            relay._bot_request_sync = original

        self.assertEqual(relay._room_threads[7], "222", "unrelated room's thread must be untouched")
        self.assertEqual(relay._room_threads[9], "444")

    def test_a_dead_cached_thread_is_dropped_and_retried_next_time(self):
        self._enable_bot_mode()
        relay._room_threads[7] = "222"

        def always_fails(method, path, body):
            raise RuntimeError("channel gone")

        original = relay._bot_request_sync
        relay._bot_request_sync = always_fails
        try:
            self._captured_info(b"RESULT|7|1|0|alice|alice,bob|1,0|0|s")
        finally:
            relay._bot_request_sync = original

        self.assertNotIn(7, relay._room_threads,
                         "a dead thread must not wedge this room forever")

    def test_match_alert_posts_into_the_same_room_thread_as_its_round(self):
        # The whole point of MATCH carrying the same game_id as RESULT: the
        # champion announcement lands as a reply in the identical thread
        # the round that decided the match just posted into, not a fresh
        # thread of its own.
        self._enable_bot_mode()
        relay._room_threads[7] = "222"
        calls = []
        original = relay._bot_request_sync
        relay._bot_request_sync = self._fake_bot_request(calls, [{}])
        try:
            captured = self._captured_info(b"MATCH|7|2|0|alice|s")
        finally:
            relay._bot_request_sync = original

        self.assertIn("threaded", captured[0])
        self.assertEqual(len(calls), 1, "must reuse the room's existing thread")
        method, path, body = calls[0]
        self.assertEqual(method, "POST")
        self.assertEqual(path, "/channels/222/messages")
        self.assertIn("alice", body["content"])


class PayloadTest(unittest.TestCase):
    """The JSON actually handed to Discord, as opposed to the text in it."""

    def _payload(self, content):
        captured = {}

        class FakeResponse:
            def read(self_inner):
                return b""

            def __enter__(self_inner):
                return self_inner

            def __exit__(self_inner, *exc):
                return False

        def fake_urlopen(req, timeout=None):
            captured["body"] = json.loads(req.data.decode("utf-8"))
            captured["user_agent"] = req.get_header("User-agent")
            return FakeResponse()

        original = relay.urllib.request.urlopen
        relay.urllib.request.urlopen = fake_urlopen
        try:
            relay._post_sync("https://discord.example/webhook", content)
        finally:
            relay.urllib.request.urlopen = original
        return captured

    def test_post_suppresses_every_mention(self):
        body = self._payload("🔔 **alice** joined **@everyone**")["body"]
        self.assertEqual(body["allowed_mentions"], {"parse": []})

    def test_post_still_carries_the_content(self):
        body = self._payload("hello")["body"]
        self.assertEqual(body["content"], "hello")

    def test_post_overrides_the_default_user_agent(self):
        # Discord's edge WAF 403s urllib's default User-Agent
        # ("Python-urllib/3.x") outright -- confirmed against the live
        # endpoint, GET included, so it is not a POST-specific quirk. A
        # request left at urllib's default fails on the very first join a
        # stock deploy tries to post, with nothing in the response body to
        # explain why.
        ua = self._payload("hello")["user_agent"]
        self.assertIsNotNone(ua)
        self.assertNotIn("urllib", ua.lower())


class BadgeTest(unittest.TestCase):
    """Platform and input badges: which tags render, and what a room that
    mixes client versions looks like.

    Both tag sets are closed and already validated server-side, so the
    interesting cases here are all the absent ones -- a client too old to send
    a tag, a player who has not fired yet this round, a tag from a client
    newer than this relay. Every one of them has to come out as *no badge*,
    because the alternative (guessing, or dropping the whole line) is how a
    mixed room starts telling people the wrong thing about each other.
    """

    def test_each_platform_tag_renders_its_own_badge(self):
        seen = set()
        for tag in "WMLAIB":
            msg = relay.build_message("alice", "fb.example", platform=tag)
            badge = msg.split("**alice**")[1].split(" joined")[0].strip()
            self.assertTrue(badge, f"tag {tag} rendered nothing")
            seen.add(badge)
        self.assertEqual(len(seen), 6, "every platform must be distinguishable")

    def test_unknown_and_missing_platform_render_no_badge(self):
        plain = relay.build_message("alice", "fb.example")
        for tag in ("", "Z", "WW", "🙂"):
            self.assertEqual(relay.build_message("alice", "fb.example", platform=tag), plain,
                             f"{tag!r} must be indistinguishable from no tag at all")

    def test_roster_badges_follow_their_own_player(self):
        msg = relay.build_result_message(1, 0, "alice", "alice,bob", "1,0", 0, "fb.example",
                                          platforms_csv="W,L", inputs_csv="M,K")
        # The headline itself contains an em dash ("Round 1 — ..."), so take
        # the last one on the first line: the roster is always what trails it.
        roster = msg.split("\n")[0].split(" — ")[-1]
        alice, bob = roster.split(", ")
        self.assertIn(relay._PLATFORM_BADGES["W"], alice)
        self.assertIn(relay._INPUT_BADGES["M"], alice)
        self.assertIn(relay._PLATFORM_BADGES["L"], bob)
        self.assertIn(relay._INPUT_BADGES["K"], bob)

    def test_a_mixed_room_badges_only_who_reported(self):
        # The room that matters: this build beside the previous release.
        msg = relay.build_result_message(1, 0, "alice", "alice,bob", "1,0", 0, "fb.example",
                                          platforms_csv="W,", inputs_csv=",K")
        # The headline itself contains an em dash ("Round 1 — ..."), so take
        # the last one on the first line: the roster is always what trails it.
        roster = msg.split("\n")[0].split(" — ")[-1]
        alice, bob = roster.split(", ")
        self.assertIn(relay._PLATFORM_BADGES["W"], alice)
        self.assertNotIn(relay._INPUT_BADGES["K"], alice)
        self.assertIn(relay._INPUT_BADGES["K"], bob)
        self.assertNotIn(relay._PLATFORM_BADGES["W"], bob)

    def test_no_tags_at_all_leaves_the_roster_exactly_as_before(self):
        before = relay.build_result_message(1, 0, "alice", "alice,bob", "1,0", 0, "fb.example")
        after = relay.build_result_message(1, 0, "alice", "alice,bob", "1,0", 0, "fb.example",
                                            platforms_csv=",", inputs_csv=",")
        self.assertEqual(before, after)

    def test_misaligned_tag_csv_is_dropped_rather_than_misattributed(self):
        # Attributing the wrong platform to a named player is worse than
        # showing none, so a length mismatch takes the whole column out.
        plain = relay.build_result_message(1, 0, "alice", "alice,bob", "1,0", 0, "fb.example")
        skewed = relay.build_result_message(1, 0, "alice", "alice,bob", "1,0", 0, "fb.example",
                                             platforms_csv="W", inputs_csv="M,K,T")
        self.assertEqual(skewed, plain)


class CountryFlagTest(unittest.TestCase):
    """Country codes render as flags; nothing finer than a country gets out.

    The second half of that is the point. This channel deliberately stopped
    carrying a joining player's coordinates when the game began advertising it
    to players (see NoLocationLeakTest and build_message), and a country is a
    different thing at a different granularity -- roughly what a server list
    shows -- not a reopening of that. These pin the distinction so it cannot
    erode into "location is fine again".
    """

    def test_a_code_renders_as_its_flag(self):
        self.assertEqual(relay._flag("US"), "\U0001F1FA\U0001F1F8")
        self.assertEqual(relay._flag("JP"), "\U0001F1EF\U0001F1F5")

    def test_malformed_codes_render_nothing(self):
        for bad in ("", "U", "USA", "us", "U1", "🇺🇸", "  "):
            self.assertEqual(relay._flag(bad), "", f"{bad!r} must not render")

    def test_country_reaches_the_join_message(self):
        msg = relay.build_message("alice", "fb.example", country="DE")
        self.assertIn(relay._flag("DE"), msg)

    def test_country_reaches_each_roster_entry(self):
        msg = relay.build_result_message(1, 0, "alice", "alice,bob", "1,0", 0, "fb.example",
                                          countries_csv="US,JP")
        roster = msg.split("\n")[0].split(" — ")[-1]
        alice, bob = roster.split(", ")
        self.assertIn(relay._flag("US"), alice)
        self.assertIn(relay._flag("JP"), bob)

    def test_a_coordinate_pair_can_never_render_as_a_country(self):
        # The one shape that must never come out as anything: whatever ends up
        # in the country field, it is two letters or it is nothing, so a
        # lat/lon misrouted into it renders empty rather than leaking.
        for coords in ("37.7:-122.4", "37.7", "-122.4", "37,-122"):
            self.assertEqual(relay._flag(coords), "")
            self.assertNotIn(coords, relay.build_message("alice", "fb.example",
                                                          country=coords))

    def test_the_datagram_geoloc_field_still_never_reaches_the_message(self):
        # End to end with both fields populated: the country posts, the
        # coordinates beside it do not.
        captured = []
        original = relay.log.info
        relay.log.info = lambda fmt, *a: captured.append(fmt % a)
        try:
            import asyncio
            asyncio.run(relay.handle_datagram(
                b"JOIN|alice|203.0.113.4|37.77:-122.42|W|US|fb.example", ""))
        finally:
            relay.log.info = original
        self.assertEqual(len(captured), 1)
        self.assertIn(relay._flag("US"), captured[0])
        self.assertNotIn("37.77", captured[0])
        self.assertNotIn("122.42", captured[0])
        self.assertNotIn("203.0.113", captured[0])


class DatagramCompatTest(unittest.TestCase):
    """Both datagram kinds are accepted in their pre-1.4 shapes too.

    fb-server and this relay ship in the same compose stack, so a version skew
    should not happen -- but "should not" is not "cannot" for an operator who
    pins one image, and the failure mode without this is every alert being
    dropped as malformed rather than posting with one field missing.
    """

    def _handled(self, datagram):
        # Same capture ResultDatagramDispatchTest uses: with no webhook
        # configured the relay logs what it would have posted, which is the
        # message content verbatim.
        import asyncio
        captured = []
        original = relay.log.info
        relay.log.info = lambda fmt, *a: captured.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(datagram, ""))
        finally:
            relay.log.info = original
        return captured

    def test_join_with_a_platform_but_no_country_still_posts(self):
        posted = self._handled(b"JOIN|alice|203.0.113.4||W|fb.example")
        self.assertEqual(len(posted), 1)
        self.assertIn(relay._PLATFORM_BADGES["W"], posted[0])
        self.assertIn("fb.example", posted[0])

    def test_result_with_tags_but_no_country_column_still_posts(self):
        posted = self._handled(
            b"RESULT|7|2|0|alice|alice,bob|1,0|0|W,L|M,K|fb.example")
        self.assertEqual(len(posted), 1)
        self.assertIn(relay._PLATFORM_BADGES["W"], posted[0])
        self.assertIn(relay._INPUT_BADGES["K"], posted[0])

    def test_old_join_without_a_platform_field_still_posts(self):
        posted = self._handled(b"JOIN|alice|203.0.113.4||fb.example")
        self.assertEqual(len(posted), 1)
        self.assertIn("alice", posted[0])
        self.assertIn("fb.example", posted[0])

    def test_old_result_without_tag_fields_still_posts(self):
        posted = self._handled(b"RESULT|7|2|0|alice|alice,bob|1,0|0|fb.example")
        self.assertEqual(len(posted), 1)
        self.assertIn("alice", posted[0])
        self.assertIn("bob", posted[0])

    def test_result_with_country_but_no_popped_column_still_posts(self):
        # A server built for the country tag (1.5) but before this feature
        # (1.6) added popped stats: 11 fields, no popped column. Must still
        # post, just with no bubbles-popped chart.
        posted = self._handled(
            b"RESULT|7|2|0|alice|alice,bob|1,0|0|W,L|M,K|US,JP|fb.example")
        self.assertEqual(len(posted), 1)
        self.assertIn(relay._PLATFORM_BADGES["W"], posted[0])
        self.assertIn(relay._flag("US"), posted[0])
        self.assertNotIn("Bubbles popped", posted[0])

    def test_an_old_servername_containing_a_pipe_is_not_read_as_a_tag(self):
        # The one genuinely ambiguous case, and why _tag_csv_ok exists: an
        # old-format datagram with a '|' in its servername has the same field
        # count as a new-format one. Only the shape of the candidate field
        # tells them apart.
        posted = self._handled(b"JOIN|alice|203.0.113.4||fb|example")
        self.assertEqual(len(posted), 1)
        # Escaped on the way out, as every display string here is -- what
        # matters is that the whole "fb|example" reached the name field
        # instead of "fb" being mistaken for a platform tag.
        self.assertIn("fb\\|example", posted[0])
        for badge in relay._PLATFORM_BADGES.values():
            self.assertNotIn(badge, posted[0])


class WeeklyRankingsTest(unittest.TestCase):
    """The player's weekly line on JOIN, and the daily LEADERBOARD post
    (fb-server's server/weeklystats.c)."""

    def _handled(self, datagram):
        import asyncio
        captured = []
        original = relay.log.info
        relay.log.info = lambda fmt, *a: captured.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(datagram, ""))
        finally:
            relay.log.info = original
        return captured

    def test_join_with_weekly_stats_adds_the_players_line(self):
        posted = self._handled(b"JOIN|alice|203.0.113.4||W|US|12,5,830,2,4,1|fb.example")
        self.assertEqual(len(posted), 1)
        self.assertIn("alice", posted[0])
        self.assertIn("fb.example", posted[0])
        self.assertIn("This week: 12 W · 5 L · 830 popped", posted[0])
        self.assertIn("#2 wins · #4 losses · #1 popped", posted[0])
        self.assertNotIn("203.0.113", posted[0])

    def test_unranked_category_shows_a_dash(self):
        line = relay._weekly_line("0,3,40,0,1,2")
        self.assertIn("0 W · 3 L · 40 popped", line)
        self.assertIn("– wins", line)

    def test_join_with_no_weekly_stats_has_no_second_line(self):
        posted = self._handled(b"JOIN|newbie|203.0.113.4||W|US||fb.example")
        self.assertEqual(len(posted), 1)
        self.assertNotIn("This week", posted[0])
        self.assertIn("fb.example", posted[0])

    def test_pre_weekly_join_still_posts(self):
        posted = self._handled(b"JOIN|alice|203.0.113.4||W|US|fb.example")
        self.assertEqual(len(posted), 1)
        self.assertIn("fb.example", posted[0])
        self.assertNotIn("This week", posted[0])

    def test_daily_leaderboard(self):
        posted = self._handled(
            b"LEADERBOARD|0|1790553600|bob=5,alice=5,carol=2|alice=1|alice=50|fb.example")
        self.assertEqual(len(posted), 1)
        msg = posted[0]
        self.assertIn("Weekly rankings", msg)
        self.assertIn("week of Sep 28", msg)
        self.assertIn("resets Monday 00:00 UTC", msg)
        self.assertIn(" 1. bob   5", msg)
        self.assertIn(" 1. alice 5", msg, "a tie shares the rank")
        self.assertIn(" 3. carol 2", msg)
        self.assertIn("Most round losses", msg)
        self.assertIn("Most bubbles popped", msg)

    def test_leaderboard_with_account_tags(self):
        # Protocol 1.6: two players both called bob, told apart by account.
        posted = self._handled(
            b"LEADERBOARD|0|1790553600|bob#7f3a=5,bob#c21e=2|||fb.example")
        self.assertEqual(len(posted), 1)
        self.assertIn(" 1. bob#7f3a 5", posted[0])
        self.assertIn(" 2. bob#c21e 2", posted[0])

    def test_final_standings(self):
        posted = self._handled(b"LEADERBOARD|1|1790553600|alice=3|||fb.example")
        self.assertEqual(len(posted), 1)
        self.assertIn("Final weekly standings", posted[0])
        self.assertNotIn("Most round losses", posted[0], "empty categories are left out")

    def test_malformed_leaderboard_is_dropped(self):
        for bad in (b"LEADERBOARD|0|x|a=1|||s",           # bad week
                    b"LEADERBOARD|2|1790553600|a=1|||s",  # bad final flag
                    b"LEADERBOARD|0|1790553600|a|||s",    # no count
                    b"LEADERBOARD|0|1790553600|a`b=1|||s",  # not a nick
                    b"LEADERBOARD|0|1790553600|a#7F3A=1|||s",  # tag not lowercase hex
                    b"LEADERBOARD|0|1790553600|a#7f3=1|||s",   # tag too short
                    b"LEADERBOARD|0|1790553600|a#`x`y=1|||s",  # tag not hex
                    b"LEADERBOARD|0|1790553600|a=1"):     # too few fields
            self.assertEqual(self._handled(bad), [], bad)


class TournamentAlertsTest(unittest.TestCase):
    """Tournament lifecycle, match progress, dispute, and champion posts."""

    def _handled(self, datagram):
        import asyncio
        captured = []
        original = relay.log.info
        relay.log.info = lambda fmt, *a: captured.append(fmt % a)
        try:
            asyncio.run(relay.handle_datagram(datagram, ""))
        finally:
            relay.log.info = original
        return captured

    def test_created_and_started(self):
        created = self._handled(b"TOUR|7|CREATED|0|0|1|alice||||fb.example")
        self.assertEqual(len(created), 1)
        self.assertIn("#7", created[0])
        self.assertIn("alice", created[0])
        self.assertIn("registration open", created[0])

        started = self._handled(b"TOUR|7|STARTED|0|0|6|alice|||8|fb.example")
        self.assertEqual(len(started), 1)
        self.assertIn("6 players", started[0])
        self.assertIn("8-player bracket", started[0])

    def test_match_outcomes(self):
        win = self._handled(b"TOUR|7|MATCH|0|1|6|alice|bob|2-1|complete|fb.example")
        self.assertEqual(len(win), 1)
        self.assertIn("Stage 1 M1", win[0])
        self.assertIn("alice", win[0])
        self.assertIn("defeated", win[0])
        self.assertIn("bob", win[0])
        self.assertIn("(2-1)", win[0])

        forfeit = self._handled(b"TOUR|7|MATCH|0|2|6|carol|dave|2-0|forfeit|fb.example")
        self.assertEqual(len(forfeit), 1)
        self.assertIn("forfeit", forfeit[0])

        bye = self._handled(b"TOUR|7|MATCH|0|3|6|eve||2-0|bye|fb.example")
        self.assertEqual(len(bye), 1)
        self.assertIn("bye", bye[0])

    def test_disputed_complete_and_cancelled(self):
        disputed = self._handled(b"TOUR|7|DISPUTED|1|5|6|alice|carol|1-1|conflict|fb.example")
        self.assertEqual(len(disputed), 1)
        self.assertIn("disputed", disputed[0])
        self.assertIn("conflict", disputed[0])

        complete = self._handled(b"TOUR|7|COMPLETE|2|0|6|alice|bob|||fb.example")
        self.assertEqual(len(complete), 1)
        self.assertIn("Champion", complete[0])
        self.assertIn("alice", complete[0])
        self.assertIn("Runner-up", complete[0])
        self.assertIn("bob", complete[0])
        self.assertIn("6 players", complete[0])

        cancelled = self._handled(b"TOUR|7|CANCELLED|0|0|2|alice||||fb.example")
        self.assertEqual(len(cancelled), 1)
        self.assertIn("cancelled", cancelled[0])
        self.assertIn("alice", cancelled[0])

    def test_malformed_tournament_is_dropped(self):
        for bad in (b"TOUR|x|CREATED|0|0|1|alice||||fb.example",
                    b"TOUR|7|CREATED|0|0|1|alice"):
            self.assertEqual(self._handled(bad), [], bad)


if __name__ == "__main__":
    unittest.main(verbosity=2)
