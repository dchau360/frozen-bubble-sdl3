<h1>Weekly rankings</h1>

<div class="boards three">
<section class="board"><h2>ROUND WINS</h2><ol id="fb-wins"><li class="empty">Loading…</li></ol></section>
<section class="board"><h2>ROUND LOSSES</h2><ol id="fb-losses"><li class="empty">Loading…</li></ol></section>
<section class="board"><h2>BUBBLES POPPED</h2><ol id="fb-popped"><li class="empty">Loading…</li></ol></section>
</div>
<div class="details" id="fb-player-stats" aria-live="polite" hidden></div>
<div class="boards" style="margin-top:16px">
<section class="board" style="grid-column:1 / -1"><h2>LATEST 20 TOURNAMENT RESULTS</h2><ol id="fb-tournaments"><li class="empty">Loading…</li></ol></section>
</div>
<p id="fb-status" class="status">Connecting to fb.servequake.com…</p>
<p id="fb-week" class="note">Resets every Monday at 00:00 UTC. Click or tap a player to view their lifetime stats.</p>

<div class="about" markdown="1">

These are this week's online multiplayer standings on this port's server at
fb.servequake.com, the same lists the game shows under **Weekly rankings** in
the online lobby. Every round played there counts: the winner (or the whole
winning team) gets a round win, every other player a round loss, and everyone
keeps the bubbles they popped. The week starts over every Monday at 00:00 UTC.

Only players signed in to an account are counted, which the game does on its
own. Players are listed as `nick#tag`: the tag comes from the player's
anonymous account, so two players with the same nickname stay apart. Bots,
unnamed players and tournament rounds are not counted.

Frozen Bubble: Battle Royale is a fan-made port, and these rankings are not run by the
original Frozen Bubble authors. Want to be on them? Get the game on the
[home page](../), pick **Net game**, and play a few rounds. Single-player runs
have their own board: [Highscores](../scores/).

</div>

<script>
(function () {
  // The rankings live on the port's own server (fb-server's WEEKLY command,
  // protocol 1.5: server/weeklystats.c). WEEKLY needs no name or account, so
  // the page just asks and closes. Reply:
  //   WEEKLY: <week_start> <wins> <losses> <popped> <me> <lobby>
  // with each list "nick#tag=count,..." (top 10) or "-".
  var SERVER = "wss://fb.servequake.com/";
  var statusEl = document.getElementById("fb-status");
  function parseList(field) {
    if (!field || field === "-") return [];
    return field.split(",").map(function (item) {
      var eq = item.lastIndexOf("=");
      return { name: item.slice(0, eq), count: +item.slice(eq + 1) };
    });
  }
  function span(li, cls, text) { var s = document.createElement("span"); s.className = cls; s.textContent = text; li.appendChild(s); }
  var statsBox = document.getElementById("fb-player-stats");
  function showPlayerStats(name, raw) {
    statsBox.textContent = "";
    var head = document.createElement("div");
    head.className = "dhead";
    span(head, "dname", name);
    var close = document.createElement("button");
    close.type = "button";
    close.textContent = "Close";
    close.style.marginLeft = "auto";
    close.addEventListener("click", function () { statsBox.hidden = true; statsBox.textContent = ""; });
    head.appendChild(close);
    statsBox.appendChild(head);
    var dl = document.createElement("dl");
    function row(label, value) {
      var dt = document.createElement("dt"); dt.textContent = label; dl.appendChild(dt);
      var dd = document.createElement("dd"); dd.textContent = value; dl.appendChild(dd);
    }
    if (raw === null) {
      row("Status", "Loading stats…");
    } else if (raw === "-" || !raw) {
      row("Status", "No recorded stats for this player yet.");
    } else {
      var parts = raw.split(" ");
      if (parts.length >= 4) {
        var wk = parts[1].split(","), lf = parts[2].split(","), tr = parts[3].split(",");
        var sp = +(parts[4] || 0);
        var rk = function (v) { return +v > 0 ? " (#" + v + ")" : ""; };
        row("This week", wk[0] + " wins" + rk(wk[3]) + " · " + wk[1] + " losses" + rk(wk[4]) + " · " + (+wk[2]).toLocaleString("en-US") + " popped" + rk(wk[5]));
        row("Lifetime", lf[0] + " wins · " + lf[1] + " losses · " + (+lf[2]).toLocaleString("en-US") + " popped");
        row("Solo games", sp.toLocaleString("en-US") + " played");
        row("Tournaments", tr[0] + " win" + (+tr[0] === 1 ? "" : "s") + " · " + tr[1] + " runner-up" + (+tr[1] === 1 ? "" : "s") + " (recent 20)");
      }
    }
    statsBox.appendChild(dl);
    statsBox.hidden = false;
  }
  function lookupPlayer(name) {
    if (!name || name === "—") return;
    showPlayerStats(name, null);
    var pws, pbuf = "", got = false;
    try { pws = new WebSocket(SERVER); } catch (e) { showPlayerStats(name, "-"); return; }
    pws.binaryType = "arraybuffer";
    var dec = new TextDecoder();
    pws.onmessage = function (ev) {
      pbuf += typeof ev.data === "string" ? ev.data : dec.decode(ev.data, { stream: true });
      var nl;
      while ((nl = pbuf.indexOf("\n")) >= 0) {
        var line = pbuf.slice(0, nl).replace(/\r$/, ""); pbuf = pbuf.slice(nl + 1);
        if (/^FB\/1\.\d+ PUSH: SERVER_READY/.test(line)) {
          pws.send("FB/1.3 PLAYERSTATS " + name + "\n");
        }
        var m = line.match(/^FB\/1\.\d+ PLAYERSTATS: (.*)$/);
        if (m) {
          got = true;
          showPlayerStats(name, m[1].trim());
          pws.close();
        }
      }
    };
    pws.onerror = function () { if (!got) showPlayerStats(name, "-"); };
  }
  function makeClickable(el, name) {
    el.classList.add("pick");
    el.tabIndex = 0;
    el.setAttribute("role", "button");
    el.addEventListener("click", function () { lookupPlayer(name); });
    el.addEventListener("keydown", function (ev) {
      if (ev.key === "Enter" || ev.key === " ") { ev.preventDefault(); lookupPlayer(name); }
      else if (ev.key === "Escape") { statsBox.hidden = true; statsBox.textContent = ""; }
    });
  }
  function fill(id, list, unit) {
    var ol = document.getElementById(id);
    ol.textContent = "";
    if (!list.length) {
      var li = document.createElement("li");
      li.className = "empty";
      li.textContent = "Nobody yet this week.";
      ol.appendChild(li);
      return;
    }
    var rank = 0;
    list.forEach(function (e, i) {
      if (!i || list[i - 1].count !== e.count) rank = i + 1;
      var li = document.createElement("li");
      makeClickable(li, e.name);
      span(li, "rank" + (rank <= 3 ? " m" + rank : ""), rank + ".");
      span(li, "name", e.name);
      span(li, "figs", e.count.toLocaleString("en-US") + (unit ? " " + unit : ""));
      ol.appendChild(li);
    });
  }
  function fillTournaments(body) {
    var ol = document.getElementById("fb-tournaments");
    ol.textContent = "";
    if (!body || body === "-") {
      var li = document.createElement("li");
      li.className = "empty";
      li.textContent = "No completed tournaments yet.";
      ol.appendChild(li);
      return;
    }
    body.split(";").forEach(function (item, i) {
      var f = item.split(",");
      if (f.length < 5) return;
      var champ = f[3] === "-" ? "—" : f[3];
      var runner = f[4] === "-" ? "" : f[4];
      var li = document.createElement("li");
      span(li, "rank" + (i < 3 ? " m" + (i + 1) : ""), "#" + f[0]);
      var names = document.createElement("span");
      names.className = "name";
      var cBtn = document.createElement("span");
      cBtn.textContent = champ;
      if (champ !== "—") makeClickable(cBtn, champ);
      names.appendChild(cBtn);
      if (runner) {
        names.appendChild(document.createTextNode(" vs "));
        var rBtn = document.createElement("span");
        rBtn.textContent = runner;
        makeClickable(rBtn, runner);
        names.appendChild(rBtn);
      }
      li.appendChild(names);
      span(li, "figs", f[2] + " players");
      ol.appendChild(li);
    });
  }
  function failed() {
    ["fb-wins", "fb-losses", "fb-popped", "fb-tournaments"].forEach(function (id) {
      var ol = document.getElementById(id);
      if (ol.querySelector(".empty") && ol.textContent === "Loading…") ol.firstChild.textContent = "—";
    });
    statusEl.textContent = "Couldn't reach the server. Try again later.";
  }
  var ws, buf = "", gotWeekly = false, gotTour = false;
  try { ws = new WebSocket(SERVER); } catch (e) { failed(); return; }
  ws.binaryType = "arraybuffer";
  var decoder = new TextDecoder();
  function maybeClose() { if (gotWeekly && gotTour) ws.close(); }
  ws.onmessage = function (ev) {
    buf += typeof ev.data === "string" ? ev.data : decoder.decode(ev.data, { stream: true });
    var nl;
    while ((nl = buf.indexOf("\n")) >= 0) {
      var line = buf.slice(0, nl).replace(/\r$/, ""); buf = buf.slice(nl + 1);
      if (/^FB\/1\.\d+ PUSH: SERVER_READY/.test(line)) {
        if (+line.split(" ")[0].split(".")[1] < 5) { statusEl.textContent = "The server doesn't keep weekly rankings yet."; gotWeekly = gotTour = true; ws.close(); return; }
        ws.send("FB/1.3 WEEKLY\n");
        ws.send("FB/1.3 TOUR HISTORY\n");
      }
      var m = line.match(/^FB\/1\.\d+ WEEKLY: (.*)$/);
      if (m) {
        var f = m[1].split(" ");
        gotWeekly = true;
        fill("fb-wins", parseList(f[1]), "");
        fill("fb-losses", parseList(f[2]), "");
        fill("fb-popped", parseList(f[3]), "");
        if (+f[0]) {
          var d = new Date(+f[0] * 1000);
          document.getElementById("fb-week").textContent = "Week of " +
            d.toLocaleDateString("en-US", { month: "long", day: "numeric", year: "numeric", timeZone: "UTC" }) +
            ". Resets every Monday at 00:00 UTC. Click or tap a player to view their lifetime stats.";
        }
        statusEl.textContent = "Live from fb.servequake.com.";
        maybeClose();
      }
      var th = line.indexOf("TOUR_HISTORY: ");
      if (th >= 0) {
        gotTour = true;
        fillTournaments(line.slice(th + 14).trim());
        maybeClose();
      } else if (/^FB\/1\.\d+ TOUR: /.test(line)) {
        if (!gotTour) { gotTour = true; fillTournaments("-"); }
        maybeClose();
      }
    }
  };
  ws.onerror = function () { if (!gotWeekly) failed(); };
})();
</script>
