# Changelog

## v2.4.177

- **Human-paced bots.** Slowed down bot think pauses across all three skill levels (Easy 1.6–2.8s, Normal 0.9–1.9s, Hard 0.6–1.3s), restricted pixel-tight gap probing to Hard, added subtle aim imprecision on Easy and Normal, and made Normal bot shot selection and swaps feel more human.

## v2.4.176

- **Redesigned tournament UI.** Full-width **Create Tournament** setup rows with LEFT/RIGHT stepping and dynamic Race target / Time limit rows, a 16-slot visual registration grid with `HOST` badge and readiness counter, two-line match cards with proper bracket tree connectors, centered 4-player brackets, and clickable section tabs for 16-player brackets.
- **Attack mode label:** renamed **Blockable** to **Cancelable** across in-game menus, help screens, and website guides.

## v2.4.175

- **Player stats lookup fixes.** `PLAYERSTATS` and tournament history lookups now match nicknames and account tags case-insensitively (fixing entries like `Dchau#bfb2` matching `dchau`).
- **High Scores Stats button & web auto-expand.** Added a visible **Stats** button on the in-game **High Scores** `POINTS`/`LEVEL` details strip, and clicking a score row on `/scores/` now automatically expands player lifetime stats without an extra click.

## v2.4.174

- **Tournament history & Discord alerts.** The server keeps the latest 20 completed tournaments (champion, runner-up and player count), shown on **High Scores** (`TOURNAMENTS`), **Rankings & Stats**, the **Tournament** screen, and `/scores/` and `/weekly/` on the web. Discord now posts tournament progress, disputes and results (with runner-up).
- **Lifetime stats & solo games played.** **Rankings & Stats** now keeps lifetime round wins, losses, bubbles popped and single-player games played across weekly rollovers.
- **Clickable player stats.** Click or tap any player on **Rankings & Stats**, **High Scores** (`TOURNAMENTS` or a selected world row), or the `/weekly/` and `/scores/` web pages to view their weekly, lifetime, solo-games and tournament stats.
- **Battle Royale spectating & tournament fixes.** Dynamic corner-slot spillover for finalists, pinned-board border with tap/key pinning, clearing `sendMalusToOne` on loss, safer server formatting and bounds checks, fixed double-forfeit runner-up, cleaner tournament browse layout, and `WATCH 0` on close.
- **Android first-launch fix & highscore metadata.** Assets extract off the UI thread on first launch, and online highscores record game version and OS version.

## v2.4.173

- **Same game speed at any frame rate.** The hurry timer, the danger warning, how long bots think and explosions now run on real time, so a slow or fast screen no longer changes them.
- **Smarter bots.** Bots find shots into narrow gaps, use Swap, and play to the room's mode (clear, pop or survive).
- **Music and sound volume.** Set each from 10% to 100% in CONTROLS & SETTINGS or the in-game menu, which also gains the colour-blind switch, so touch and gamepad players can reach it.
- **Random levels are an endless streak.** Your score carries from board to board until you lose, and a loss starts over at RANDOM 1.
- **Fixes:** 3–5 player side boards shoot from the cannon's centre; the chain-reaction Yes/No prompt shows which button is picked and takes a pad's A; sharper text in the browser; the room's creator leaving no longer ends the match for everyone; a player leaving right after a round no longer loses that round's result; and the server takes more players at once, never stalls on the master server, and limits floods of reports, scores and PIN requests.

## v2.4.172

- **Popups no longer let input through to the screen behind them.** With the guide, the team picker or the Report / Block page open, typing no longer went into a lobby field underneath, the room's A key no longer opened the team picker on top of the guide, and a tap on a chat line or the connecting indicator behind the guide no longer acted on it. Every popup in the menus now takes all keys, typing and taps while it is open.

## v2.4.171

- **Pick start level works on phones and tablets.** The screen only took typed digits, so a tap just started level 1. It now has -10, -1, +1, +10 and START buttons, and in the browser on a phone or tablet it asks for the level in a popup as it opens. On a keyboard, LEFT/RIGHT step by 1 and UP/DOWN by 10.

## v2.4.170

- **Typing in lobby chat no longer starts or leaves the game.** In the expanded chat field, an "s" started the room's game for the host and a "p" left the room. Letters typed into any menu field now stay in the field.
- **Pick start level types each digit once.** On desktop every digit went in twice, and the number pad's 1-9 now work too.
- **More fields work with a phone or TV keyboard.** The server port and join-by-name fields now take on-screen keyboard input, and in the browser on a phone or tablet a new high score asks for your name in a prompt (there was no way to type one before). High-score names no longer cut a letter in half.

## v2.4.169

- **Steadier online connections.** The game, the online highscores and lobby bots now share one connection layer on every platform. The browser version waits for the server's greeting before counting itself connected, like the desktop and phone versions, and a connection that can't keep up is dropped cleanly instead of stalling the game.
- **Text fields behave the same everywhere.** Lobby chat, changing your name, the server list's name, the server address, the 1-player name prompt and the account screen's code and PIN fields now share one editor. On Android, Backspace in chat and the name fields no longer gets lost and keeps erasing when held; in the browser on a phone or tablet, the prompts take the same characters as typing does and never cut a letter in half.

## v2.4.168

- **Steadier, clearer aim guide.** The dotted aim line no longer shimmers or crawls while you hold still; it only moves when your aim does. The landing ghost where the shot will stop is now a bright, outlined ring that stands out on any background.

## v2.4.167

- **Level 100 is playable again (1-player).** Clearing level 99 used to end the campaign instead of moving on to level 100, and continuing after a loss on level 100 exited to the title screen. Now all 100 levels can be played and retried.
- **Sharper aim guide, better audio, and faster multiplayer loading.** The aim guide now uses real bubble collision with a landing ring, combos step up in pitch with gentle stereo panning in multiplayer, music switches no longer pause the screen, and the sleeping penguin snores. Rooms with many players load much faster thanks to shared penguin sprites.
- **Fixes for local multiplayer, controls, menus, and online safety.** Fixed mini-board penguin, hurry, dot, and disconnect overlays in 2–5+ player games; Player 2's default fire key no longer flips colorblind mode; Player 5 bindings and controller defaults work properly; the Aim guide setting saves across restarts; desktop windows are resizable; mobile chat slash commands execute properly; and server/network hardening prevents banned-score linking via PIN and malformed packets.

## v2.4.166

- **The clock stops on a cleared level (1-player).** The run's TIME used to keep counting while the level-cleared card was up, so the time saved with your highscores included however long you took to move on. Now it stops when you clear a level and carries on from the same figure when the next one starts.

## v2.4.165

- **An ad every ten levels (Android, 1-player).** Moving on from the cleared card of level 10, 20, 30 and so on now shows an ad, as Continue already did. Still never more than one every three minutes, never in online, local or training games, and buying ad removal still turns them off. The privacy policy says so.

## v2.4.164

- **Android TV boxes without Wi-Fi can install the game again.** v2.4.163 told Google Play the game needs Wi-Fi, which would have hidden it from TV boxes connected only by cable. Wi-Fi is optional again. v2.4.163 never reached Google Play; this release carries its change to ads.

## v2.4.163

- **Ads come straight from Google AdMob (Android).** The ad service the game used, Appodeal, failed to start Google's ads on every launch, so for the next two weeks the game asks Google AdMob for ads directly. Nothing changes in when ads appear: only when you leave an online game or choose Continue, never more than one every three minutes, and buying ad removal still turns them off. Where the law asks for consent, Google's consent form asks first, and Ad privacy choices in Controls & Settings reopens it. The privacy policy says so.

## v2.4.162

- **Pausing stops the clock (1-player).** A pause used to keep the run's TIME running, so the time saved with your highscores included every pause, and a paused level still lost its time bonus. Now the clock stops while the game is paused, as do multiplayer training's two minutes and a Timed round's clock.
- **Windows download is back.** v2.4.161 shipped without a Windows installer because a package mirror the build uses served a broken file. This release has one again.

## v2.4.161

- **Ad setup moved to a new Google AdMob account (Android).** Google ads in the Android version now come through the game's other AdMob account. Nothing changes in how often ads appear, and buying ad removal still turns them off. Where the law asks for consent, the consent form now comes from that account and has a Do not consent button in Europe.

## v2.4.160

- **Ads are ready sooner (Android).** The ad service now starts a few seconds after the game opens instead of waiting for the online lobby, so an ad can be ready by your first break. It shows nothing on its own: ads still appear only when you leave an online game or choose Continue, never more than one every three minutes, and buying ad removal still turns them off. Where the law asks for consent, the ad consent form now appears shortly after launch. This is v2.4.159's change; that version never reached Google Play.
- **Correct version number (Android).** The Android build of v2.4.159 called itself 2.4.158 in Settings.

## v2.4.159

- **Ads are ready sooner (Android).** The ad service now starts a few seconds after the game opens instead of waiting for the online lobby, so an ad can be ready by your first break. It shows nothing on its own: ads still appear only when you leave an online game or choose Continue, never more than one every three minutes, and buying ad removal still turns them off. Where the law asks for consent, the ad consent form now appears shortly after launch. The privacy policy says so.
- **About and contact page.** The website has a new About page saying who makes the game and how to reach us, and a sitemap for search engines.

## v2.4.158

- **New online rooms start with a bot.** When you create a game room, a bot joins right away so you have someone to play even on a quiet server. Set Bots to 0 to remove it, or add more.
- **Bots join faster.** Fixed a server delay that could keep a bot from appearing in a room for up to 30 seconds.
- **New name on the website.** The site now calls the game Frozen Bubble: Battle Royale, the same name as on Google Play.

## v2.4.157

- **Fewer, better-timed ads (Android).** Entering the online lobby no longer shows an ad. Ads now appear only when you leave an online game or choose Continue after losing a 1-player game, and never more than one every three minutes. Buying ad removal still turns them all off. The privacy policy says so.

## v2.4.156

- **Google AdMob added to the Android ads (Android).** Google AdMob is now one of the ad networks the Android version can show ads from, alongside the existing ones. Nothing changes in how often ads appear, and buying ad removal still turns them all off. The privacy policy lists AdMob among the ad networks.

## v2.4.155

- **Chain reactions explained correctly.** The multiplayer rules help used to say that bubbles knocked loose by a pop fly to an opponent's board. They don't: with chain reactions on, a falling bubble flies back into a gap on your own board where it completes a group of its colour and pops it, which can set off another chain. The help now says so.

## v2.4.154

- **See a high score's full details.** On the High Scores screen, tap a score (or press Space / a gamepad's Y and use the arrows) to highlight it and see its whole record under the list: full name, level, time, shots, input, country and, on the online boards, the date it was set. After a run, the name panel shows the score you're naming. The website's high scores page does the same when you click or tap a row.

## v2.4.153

- **Ad after Continue (Android).** In a 1-player game, choosing Continue after losing now shows an ad before you retry the level.
- **Country flags for browser players.** Players on the web version now get their country shown in the online high scores and in Discord alerts, like players on other platforms. It is worked out on the server from the connection and the address is never shown.
- **Report / Block button fits.** The REPORT / BLOCK button above the chat is wider so its text no longer overflows.

## v2.4.152

- **Report and block from the chat.** Online, press B in the lobby or a room, tap REPORT / BLOCK above the chat, or tap someone's chat line to open a page listing the players with Report and Block buttons. Block hides a player's chat on your device; Report tells the server's operator. The typed /report and /block commands still work.

## v2.4.151

- **More in the in-game menu.** The menu button at the top left now has Restart level and Start over in a classic 1-player game (each asks first), Sound and Music switches, and Controls, where you can change your keys or gamepad buttons without leaving the game. Online, Quit is now Leave and asks first, since the round counts as a loss.
- **Continuing ends a run's high scores.** In a 1-player game, once you Continue after losing (or Restart level from the menu), the rest of that run no longer counts for the high score tables. What you'd already scored still counts, and Start over begins a run that counts again.
- **Gamepads work in the in-game menu.** The D-pad, A and B/Start now move around it, pick and back out.

## v2.4.150

- **Account PIN.** Instead of typing your 16-character account code on another device, open Account code and choose Set PIN to pick a 4-to-8-digit PIN under your name. On the other device, choose Link with PIN and enter the same name and PIN: it then plays as your account on the online high scores, and its own scores are added to yours.
- **One entry per name on the online high scores.** If you ended up with several accounts under the same name, the board now shows only your best one.

## v2.4.149

- **Back button on every menu screen.** A Back button now sits at the top left of every screen past the title menu, from the 1-player menu and settings to the server lists, lobby, game room and High Scores. Tapping it does the same as ESC.
- **In-game menu.** A menu button at the top left of every game opens RESUME and QUIT, so a touch screen always has a way out. Games on your own device pause while it is open; online games keep going. ESC still quits straight away.
- **Bots join rooms again.** If your name ended in a space, adding a bot to your online room failed with "invalid bot name". Names are now trimmed, and the server accepts it either way.

## v2.4.148

- **Online high scores from the continue screen.** After losing a level, the CONTINUE? card has an ONLINE HIGH SCORES button under Continue and Start over. It opens the high scores page and leaves the choice waiting for you.
- **Exit and Discord when a match ends.** Once an online match is won, the stats screen has EXIT, back to the lobby, and DISCORD RESULTS, which opens the #net-games channel where the match is posted. D or a gamepad's Y opens it too.

## v2.4.147

- **The new game screen for everyone.** Every 1-player game now has the score card (level, score, shots and time), the level cleared, game over and pause cards, the level dropping in row by row and "N DROPPED!". The In-game theme setting is gone; the Bubbles setting (Candy or Classic) still picks the bubbles.
- **Controls & Settings looks the same in every menu style.** The Modern style now shows the classic settings screen, like the online screens.

## v2.4.146

- **Online screens back to their classic look.** The NET GAME and LAN GAME server lists, the online lobby, the game room with its chat, and Set Teams are drawn the classic way again in every menu style, Modern included. The Modern style still dresses the title screen, the 1-player menu and Controls & Settings.

## v2.4.145

- **New ad provider on Android.** Ads now come through Appodeal instead of Google AdMob. As before, a full-screen ad can show when you enter the online lobby, and Remove Ads still turns them off for good.
- **Ad privacy choices.** A new row in Controls & Settings on Android lets you review or change how ads use your data, where the law gives you that choice.
- **Android 7.0 or newer.** The Android version now needs Android 7.0; Android 6.0 is no longer supported.

## v2.4.144

- **Easier to read online on a phone.** The online lobby, game room, Set Teams and server lists use bigger text and taller rows. Long lists scroll inside their card: swipe, use the arrow keys or the mouse wheel, or tap a half-shown row. Chat still shows four lines. In the game room, Bots and Bot skill moved to the end of the rules list.
- **Modern server lists.** The NET GAME and LAN GAME lists now match the Modern menu style, with each server's ping shown as a coloured chip.
- **New app icon.** A candy bubble in the launcher, aimed at the bubbles above.

## v2.4.143

- **Swap in local multiplayer.** Every player on a shared screen now has a Swap pocket and their own Swap key: B for player 2, Q for player 3, U for player 4, keypad 7 for player 5, and X on a gamepad. Change them in Controls & Settings.
- **Choose when new rows drop.** In multiplayer a new row still drops onto your board every 12 shots by default, as in the original. Now the room's Rows setting and the local game's Row collapse can make it every 15 or 20 shots, or turn it off, for each player.

## v2.4.142

- **Swap shots stand out.** A bubble shot from the Swap pocket now has a glowing ring round it all the way up, and a "SWAP!" tag pops up over the launcher, at every game speed.

## v2.4.141

- **Swap replaces Skip shot.** A pocket now sits beside the next bubble. Press Swap (Right Shift, a right click, or a tap below the board) to put the loaded bubble in it and bring the next one up; press it again to shoot the pocketed bubble, and the loaded one takes its place. Fire still shoots the loaded bubble. The pocket empties every level.
- **Swap counts for high scores.** Runs that use it now go on every high score table, local and online.
- **How to play.** A new page in the 1-player menu and in Controls & Settings shows the launcher, next bubble and pocket with your own controls. It replaces Local multiplayer in the 1-player menu; that's still on the title screen's 2P button.
- The Swap hint now shows at the start of every run.

## v2.4.140

- **Skip shot.** A second fire button that shoots your next bubble straight away and keeps the loaded one in the launcher: a bubble swap and a shot in one press. Right Shift on the keyboard (change it in Controls & Settings), right click with the mouse, or a tap on the strip around the launcher on a touchscreen. It works in 1-player and online games. A 1-player run that uses it is kept off the high score tables. A short hint at the start of a run shows your control until you've used it.
- **Safer online games.** Bubble colours sent by other players are now checked before they're drawn, so a modified game can no longer make yours misbehave.

## v2.4.139

- **Modern lobby, settings and Set Teams.** With the Modern menu style, the online lobby, the Controls & Settings screen and the Set Teams page now use the same cards as the rest of the menus. The lobby lists every room with its players, and your key bindings show as keys.
- **Auto teams from the keyboard.** On the Set Teams page, the host's Auto buttons can now be reached with the keyboard or a gamepad (UP from the first player), not only by tapping.
- **"You Win!"** The round-end banner no longer says "You Wins!".

## v2.4.138

- **Modern game room.** With the Modern menu style, the online game room is laid out as cards: the room and the host's Start button along the top, the match rules with each player's settings under them, the players with their teams, and the chat along the bottom. Settings show as switches, and every row can be tapped.
- **Browser version updated.** v2.4.137 did not reach the browser version; this release brings it up to date.

## v2.4.137

- **Sharper text on big screens.** Menu and game text is now drawn at your screen's real resolution instead of being stretched up from 640×480, so it stays crisp on large windows, fullscreen and high-density (Retina) displays. The board and sprites look the same as before. GRAPHICS Low turns it off.
- **Modern menu style.** A new **Modern** look for the title screen, matching the modern in-game theme: dark rounded cards, with a candy bubble on the selected row. Every player is switched to it once with this update; pick another look with **STYLE** on the title screen and it is kept.
- **Modern 1-player menu.** With the Modern style, the 1-player menu is a card too. Each game mode has a line saying what it does, and the settings are switches. **LEFT/RIGHT** now flip a setting in the 1-player menu, in either style.

## v2.4.136

- **Level cleared shows that level's points.** The score on the level-cleared panel (both themes) is now what the level just earned, time bonus included, rather than the run's running total. The total is still in the score panel.

## v2.4.135

- **P pauses 1-player games.** Most keyboards (every Mac's included) have no Pause key, so **P** now pauses and resumes a 1-player game too. The Pause key, gamepad Start and the on-screen button still work.
- **Run time in the original theme.** A 1-player game in the original theme now shows **Time: 3'07"** under the shot count: the whole run's time, the same clock the high score tables use. It keeps going when you Continue, and stops while paused or once a level is finished. The modern theme's score panel already showed it.

## v2.4.134

- **A time bonus for clearing a level, like Bust-a-Move's.** In 1-player games, clearing a level in 5 seconds or less is worth 5,000 points, then 84 less for every second after that, down to nothing at 65 seconds. It replaces the flat 1,000 every clear used to get. The level-cleared panel now shows how long the level took and the bonus it earned.

## v2.4.133

- **Modern in-game theme.** A fresh look for the game screen, on by default, with glossy candy bubbles (colour-blind versions too). A 1-player game gets a score panel on the left with level, score (counting up), shots and time; new cards for level cleared, game over (with the Continue / Start over buttons) and pause; the next level dropping in row by row; and a big "N DROPPED!" when a shot cuts bubbles loose. The background, penguin, launcher, sounds and scoring are unchanged. Turn it off with **In-game theme → Original** in the 1-player menu. Online and local multiplayer games keep their original screens.
- **Bubbles setting.** The candy bubbles have their own switch, **Bubbles → Candy / Classic**, also in the 1-player menu, so you can keep the modern screens with the original bubbles (or the other way round). It applies in every mode. To make room, the small rows at the bottom of the 1-player menu are a little shorter.
- **Pause button in 1-player games.** A round pause button in the top-right corner pauses the game with a click or tap, in either theme. That makes pausing possible on phones and tablets, which have no Pause key. While paused it turns into a play button, and a tap anywhere resumes.

## v2.4.132

- **1-player aim guide, and runs with it on don't count.** The 1-player menu has a new **Aim guide** switch (off by default) that draws the bounce line for your shot. A run played with it on is kept out of every high score table, your own and the online ones. If it's on when you press START, Pick start level or Multiplayer training, the game asks whether to turn it off first; "Play without scores" keeps it on.
- **Points pop up where your shot lands.** In 1-player games, every shot that pops bubbles shows a "+N" on the spot where it hit: the points from that shot, counting the bubbles that fall and any chain bonus. It floats up and fades out after a second.

## v2.4.130

- **Switching between mouse and keyboard no longer loses a level's score.** In a 1-player game, a level where you used both the mouse (or touch) and the keyboard (or gamepad) used to count for no high score table, locally or online. It now counts as mouse/touch. The game's own hurry-up shot, fired when you wait too long, counts as keyboard, so on a mouse level a single long pause was enough to lose it. That's how a mouse run to level 64 showed up online as level 54. The High Scores screen, the web page and the docs now say so.

## v2.4.129

- **"World" dropped from the high score names.** The High Scores tabs are now MY SCORES, POINTS and LEVEL. The 1-player menu switch is now **Online highscores**, and the web page is just **Highscores**. Your setting is kept.

## v2.4.128

- **World points comes before World level.** On the High Scores screen the tabs are now MY SCORES, WORLD POINTS, WORLD LEVEL, and UP/DOWN goes through them in that order. The world highscores web page lists World points first and opens on it.
- **Shot count in 1-player games.** A classic 1-player game now shows **Shots: N** under the score: how many bubbles you've fired this run. Like the run's clock, it keeps counting when you **Continue** after losing and starts over with **Start over** or a new game.
- **High scores keep the shots.** Each new record on the High Scores screen shows how many shots the run took, as a small tag on its picture. The World Level board in the game and on the web page has a **Shots** column too. Records from before this change have none. The World Points board doesn't show shots: a points record is one life, and the run's total doesn't describe it. Shots never change the ranking.
- **World highscores refuse runs with too few shots.** Every level you clear takes at least one shot, so this port's server turns away a run claiming fewer shots than levels cleared.

## v2.4.127

- **Dates on the world highscores web page.** Each run on the web page now shows the day it was set. Runs from before this change have no date.
- **High scores show keyboard and mouse together by default.** The High Scores screen and the world highscores web page now open with both inputs on, each entry tagged **KB** or **M/T**. If you already picked one, the game keeps your choice.
- **World highscores refuse impossible runs.** This port's server now turns away runs no real game could produce, such as clearing levels faster than one a second, or far more points than a level can give. Real runs are well inside the limits.

## v2.4.126

- **Account code in the 1-player menu and High Scores.** Your account code, which your world highscores and weekly ranking are kept under, can now be viewed, copied or changed from the 1-player menu (**Account code**, under World highscores) and from the High Scores screen's World Level and World Points tabs (an **Account code** button next to Open in browser; Back returns you to High Scores). Before, the only way in was from the online server list.
- **Delete account.** The Account code screen has a new **Delete account** button. It asks this port's server (fb.servequake.com) to delete everything it keeps for your account, your world highscores and your weekly ranking line, then gives this device a new code. It asks you to confirm first, and if the server can't be reached nothing is changed. Before, the all-time world highscores stayed until you asked by opening an issue. The privacy policy describes this.
- **Gamepad: X (Square) moves between buttons** in menus that have more than one. On the High Scores world tabs it switches between Open in browser and Account code; in popups and the account screen it does what TAB does.
- **High scores always show the input.** Every entry on the High Scores screen and the world highscores web page now carries its **KB** or **M/T** tag, not only when both inputs are switched on.

## v2.4.125

- **Country on the world highscores.** World board entries now show the player's country: a code next to the name in the game, and a flag on the web page. It's the country the game already looks up when you play online, saved and sent with your runs. If you only play solo, or in the browser, no country is sent and none is shown. The privacy policy describes this.
- **Show keyboard and mouse scores together.** On the High Scores screen the KEYBOARD and MOUSE/TOUCH tabs are now separate switches: turn both on to see one list with each run tagged **KB** or **M/T**. LEFT/RIGHT steps through keyboard, mouse/touch, and both. The game remembers your choice, so if you play with the mouse, the mouse scores are what you'll see. The world highscores web page has the same switches, and the game's **Open in browser** button opens it with your current selection.

## v2.4.124

- **Name prompt before a 1-player game.** If world highscores are on and you haven't set a name, START in the 1-player menu first asks for one, prefilled with your computer's login name on desktop, so your runs don't go on the world board as `unnamed`. **Save and play** keeps the name (the same one online play uses); **Skip** or ESC plays without one, and it won't ask again until you restart the game.
- **Fixed: Copy code on the Account screen in the browser (itch.io).** It said "Copied" but nothing reached the clipboard, because itch.io's embedded page isn't allowed to use the browser's clipboard API. It now copies a way that works there, and if even that fails it shows the code in a box to copy from.
- **Fixed: browser runs on the world highscores showed as "unnamed".** In the browser version the name you set was only used online, so every world-board run went up as `unnamed`. Runs now carry your name. A run already on the board picks up the name with your next submitted run.

## v2.4.123

No gameplay changes; this release only speeds up how builds are tested.

- **Faster test runs.** Every test that starts its own game server now picks a free port, so the test suite runs in parallel: about 90 seconds instead of about 9 minutes locally.
- **Faster releases.** The sanitizer build runs on GitHub's runners alongside the Linux build instead of queuing behind it on the self-hosted machine, and a release commit is no longer built a second time on `main` right before its tag build.
- **Builds fall back to GitHub's runners reliably.** A job only goes to the self-hosted machine when it is both awake and its runner is online. Before, GitHub's own runner list could override that check and send a job to a sleeping machine, where it sat queued.

## v2.4.122

- **Graphics with LEFT/RIGHT.** The title screen's **GRAPHICS** row now takes LEFT/RIGHT (or the D-pad) too, stepping the quality level either way, like the **STYLE** row. RIGHT goes the same way ENTER and a tap always have. In every theme but Classic, whose row is the original artwork, the label shows `< >` arrows while selected.

## v2.4.121

- **Menu style with LEFT/RIGHT.** On the title screen's **STYLE** row, LEFT/RIGHT (or the D-pad) now step back and forth through the menu themes, and the row shows `< >` arrows while it is selected. ENTER and a tap still step forward.
- **Weekly rankings on the web.** This port's server's weekly rankings (round wins, round losses, bubbles popped) are now also a web page at https://fb.servequake.com/weekly/, next to the world highscores at /scores/. Both are linked from the top of the site.
- **Server:** a round's Discord result post, when it has to wait for a seat's stats, now waits the full 2 seconds instead of anywhere from 1 to 2.

## v2.4.120

- **World highscores.** Your best classic single-player runs now go on a world board, shared by everyone playing Frozen Bubble: SDL3. There are two boards: **furthest level** cleared from level 1, with the faster time breaking ties, and **most points** scored in one life (the score starts over at every death). Both are split into keyboard/gamepad and mouse/touch like your own tables. Open **High Scores**, then **WORLD LEVEL** or **WORLD POINTS** (UP/DOWN, or tap the tab), to see the all-time and this-week top 10 and your own rank. **Open in browser** shows the same board as a web page at https://fb.servequake.com/scores/. Runs are sent under your anonymous account, shown as `nick#tag`, once you're back in a menu, and are kept until then if you're offline. It's on by default; turn off **World highscores** in the 1-player menu to stop sending. Scores aren't verified yet. This needs a server running this version (protocol 1.7).
- **Continue? after a death.** Losing in a classic solo game now asks whether to continue. **Continue** retries the level you died on with your score back to 0; the run's clock keeps going. **Start over** goes back to level 1 as a new run. Choose with LEFT/RIGHT and ENTER, the gamepad, or a tap on either button. This replaces the **Arcade Mode** setting, which is gone from the 1-player menu.
- **Removed the petitain.be highscore upload.** The old opt-in setting that sent your nickname, a device id, and your score and level to a third-party site when a solo game ended is gone. The world board replaces it, run on this project's own server and covered by its privacy policy.
- **Privacy policy** updated for the world board: what is sent, where it's shown, how to turn it off, and how long it's kept.

## v2.4.119

- **Account code screen.** A new **Account code** row on the LAN GAME and NET GAME screens shows your recovery code. Copy it, type it into another device to carry your weekly rankings over, or enter a code you saved earlier. **New account** replaces the code with a fresh one, which is also how you delete your account: without the old code nobody can sign in as it again, and the server forgets its weekly line at the Monday reset.
- **Discord posts show account tags.** Join alerts and round results now name signed-in players the way the weekly rankings do, for example `bob#7f3a`, so two players called "bob" can be told apart.
- **Privacy policy** gains a "Deleting your account" section.

## v2.4.118

- **Anonymous player accounts, so weekly rankings belong to you rather than to a name.** The first time you play online, the game creates a random recovery code on your device and uses it to sign in to servers automatically; there's nothing to register or type. Two players who both call themselves "bob" now get separate lines in the weekly rankings, shown as `bob#7f3a` and `bob#c21e`, and changing your nickname keeps your line. Only signed-in players are ranked, which needs this version of both the game and the server (protocol 1.6); older games still play normally but aren't ranked. The weekly stats kept by name before this start the week over.
- **Fixed: the desktop game sent its platform badge after its nickname**, so a server's Discord join alert never showed which platform a desktop player joined from.
- **Privacy policy updated** for the anonymous account: what the recovery code is, that it stays on your device, and that servers only see a public key and a short account tag.
- **Default names no longer count in the weekly rankings.** "unnamed", "android_user" (shown as "android_us") and "web_user" are what the game fills in when a player never picks a name, so each one lumps many strangers together. The server now leaves them, and their numbered variants such as "unnamed2", out of the weekly stats, and drops any they already hold when it restarts.
- **Choose a name before going online.** Picking a server without ever having set a name now asks for one first, prefilled with your computer's login name where there is one, and then connects. Before, the game silently used the login name or one of the defaults above.

## v2.4.117

- **The lobby's Online list now shows you.** You're listed first, marked "(you)", with your weekly rank badge if you have one. Before, the list left you out, so a lobby with only you in it said "No free players", which read as if the server couldn't see you. When nobody else is free it now says "No one else in the lobby".

## v2.4.116

- **Weekly rankings.** Servers now track each player's round wins, round losses and bubbles popped for the week (Monday 00:00 UTC to Monday), with a ranking for each. Bots are never counted, but a human's rounds still count when bots are seated. A new **Weekly rankings** row in the online lobby opens a screen with the top 10 in each category and your own line. Players in the lobby's Online list show their wins rank as a gold `#N` next to their name. This needs a server running this version (protocol 1.5). Against an older server, the screen says the server doesn't have rankings yet.
- **Weekly stats on Discord.** A player's Discord join alert now includes their weekly line. The server posts the current standings once a day, and the final standings when the week rolls over. Operators running the Docker stack get a new `fb-data` volume, so weekly and all-time stats survive container rebuilds. See `SetupServer.md`'s "Weekly rankings" section.
- **Discord round alerts show how long the round took**, right after the round number (for example "Round 3 · 1:01").
- **The post-round stats note now points to the `#net-games` Discord channel**, which replaces `#now-playing`.
- **Privacy policy updated** to describe the weekly rankings: nicknames and per-week round counts, kept for the current week only.

## v2.4.115

- **Fixed replay desync on a network round transition that inherited a stale danger-blink animation state.** The board's "about to need compression" blink animation advances two counters every frame once it's close to that point, independent of anything the player does. Neither a new match nor a new round within an ongoing match ever reset them — a new match got away with it because a fresh game object starts them at their defaults anyway, but a round transition mid-match (`ReloadGame()`) kept whichever mid-blink values the previous round happened to leave behind. Replaying such a round always rebuilds through the fresh-object path, so it silently disagreed with what live play actually had, producing a mismatch on the replayed round's very first frame with no player action involved. Fixed by resetting both counters on every round transition, matching the sibling timers already reset there. Recordings captured before this fix already have the mismatch baked in and will still show as desynced; anything recorded from this version on is unaffected.

## v2.4.114

- **Fixed the Replays page's Export control never actually exporting anything.** The page uses one shared cursor for both "which replay is highlighted" and "which of Export/Import/Keep-count is focused." Reaching Export necessarily moved that cursor off the replay you'd picked, so by the time Export activated it always found itself sitting on its own row instead of a real entry and silently refused with "Select a replay to export first" — on every input method (tap, keyboard, gamepad), not just touch. Fixed by remembering the last entry the cursor was actually on and exporting that.

## v2.4.113

- **Fixed replay platform-compatibility tests failing on non-x86_64 Linux.** `ComputeCurrentPlatformFloatProfile()` only recognized `linux` + `x86_64`, so any other Linux architecture (e.g. aarch64, the arch behind Fedora COPR builds) fell back to profile 0 and tripped `replay-format-test`/`replay-library-test`'s `!= 0` assertions. Added a real `kPlatformProfileLinuxArm64` bucket, matching the arm64/x86_64 split macOS and Android already have. Reported in issue #125.

## v2.4.112

- **Discord round-result alerts now include each player's bubbles popped.** A new bar chart under the round message shows who popped the most, alongside the existing win-count chart. Unlike every other field in that message, this one is self-reported by each client rather than the server's own bookkeeping — the server now cross-checks it against how many shots that player actually fired this round and clamps (flagging with `*`) anything wildly implausible, rather than trusting it outright. Getting every player's count in also means the alert now waits up to ~2 seconds after a round ends (for stragglers) rather than posting the instant the round's winner is known; the in-game "X wins!" lobby message is unaffected. See `CLAUDE.md`'s "Discord popped-stats" section and `server/discord-relay/README.md`'s "Bubbles popped chart" section for server operators running their own relay.

## v2.4.111

- **Mouse/touch aim now defaults to on for desktop clients.** Previously only the browser (WASM), iOS, and touchscreen Android devices got a `true` default; Linux/macOS/Windows started with it off. A player's own saved preference always wins — this only changes what a fresh install starts with.
- **Fixed the title-screen theme reverting to Slate on every restart.** Cycling the MENU STYLE row updated the setting in memory and wrote it into the in-memory settings dictionary, but never ensured the `[Menu]` section header existed first. For anyone whose `settings.ini` predated the Menu Style feature (no `[Menu]` section yet), the ini writer silently drops any key under a section it can't enumerate — so a newly chosen theme applied for that session but reverted on the next launch. Fixed by creating the section header before writing the key, matching how other settings already guard against this.

## v2.4.110

- **Fixed replay desync when a hosted bot's own owner attacked it.** `PumpBotConnections()` credited a hosted bot's malus queue inline the moment its human host sent it an attack (the only place that message ever arrives, since the server never echoes a sender's own message back to their own connection) — bypassing the step log every other inbound network effect goes through for replay. Since the malus queue is part of the hashed board state, a replay of such a round would silently diverge the instant the attack landed, then desync outright once the queue was drained a few frames later. Fixed by routing that credit through the same step log as everything else.
- **Added keyboard/gamepad focus navigation to the replay playback screen's control bar.** Pause, speed, restart, exit and shot-navigation previously only had direct hotkeys (SPACE, LEFT/RIGHT, R, comma/period) with no way to reach them by moving a visible cursor, unlike every other screen in the menu. LEFT/RIGHT now moves a gold-highlighted focus cursor along the six buttons and ENTER activates whichever one is focused; UP/DOWN adjusts the focused control's own value where one exists (speed). The existing direct hotkeys are unchanged.

## v2.4.109

- **Fixed replay desync on network rounds that auto-advance mid-frame.** When a network round transitions to the next round automatically (e.g. a hosted bot's own server connection sending the final "ready" signal while a simulation step is already executing), the round restart was happening *inside* an in-flight simulation frame rather than at the start of a fresh one. That made the recorded round's starting step number collide with its own first recorded step, so a replay of such a round would immediately report a desync on the very first frame of playback. Fixed by ending that transition frame immediately after starting the new round, matching every other round-start path. Recordings captured before this fix already have the bad data baked in and will still show as desynced; anything recorded from this version on is unaffected.

## v2.4.108

- **This is the release that actually ships what v2.4.107 attempted.** The `v2.4.107` tag's CI build failed on Linux and Windows before publishing anything (a missing `<cstddef>` include broke the GCC build, and a `std::filesystem::path` was passed where `const char*` was expected, breaking the MinGW build) — no GitHub Release or itch.io deploy went out under that tag. Both are fixed here; no functional changes beyond v2.4.107's own content below.

## v2.4.107

- **Replay recording and playback.** Every finished round is now automatically captured and saved to a rolling on-device library (default: last 5, configurable 0–20 in Settings → Controls & Settings → Replays), with no measurable effect on live gameplay — capture runs off a deterministic step log of each seat's controls plus periodic state-hash checkpoints, and a bad or corrupted recording fails safely rather than crashing or drifting into nonsense. The new **Replays** page lists every saved round with mode, player count, duration and outcome, and plays it back full-screen with pause/resume, 0.5×–4× speed, restart, and shot-by-shot seeking (`,`/`.` or the on-screen skip buttons) — every control is reachable by keyboard, gamepad, and tap alike. Replays can be exported to a `.fbr` file and re-imported on desktop, WASM (browser download/file-picker) and Android (system document picker); a file recorded on an incompatible platform is flagged rather than silently mis-played. iOS stays a stub pending its App Store distribution blocker.
- **Fixed the Discord round-result stats message misreporting touchscreen shots as mouse on WASM/itch.io.** WASM's in-game fire handling deliberately dispatches off a single synthetic mouse-click event to avoid double-firing on a real tap, which meant it always reported `fromTouch=false` regardless of whether the shot came from an actual mouse or a phone's touchscreen. A small bookkeeping flag (mirroring the existing menu-tap echo guard) now tracks the real preceding touch event so the input-device badge — in-game, in the lobby, and in Discord's round-result message — correctly shows touch for touch and mouse for mouse. No change to fire/aim/swipe handling itself.

## v2.4.106

- **Fixed the Windows client never seeing the public server list.** `NetworkClient::FetchPublicServers()`/`DetectGeoLocation()`/`DetectCountry()` fetched their URLs by shelling out to `curl` via `popen()`, using POSIX shell syntax (a single-quoted URL, `2>/dev/null` for stderr). `popen()` on Windows always runs its command through `cmd.exe`, which understands neither — so the fetch silently returned zero servers, and fb.servequake.com (or any other listed server) never showed up in the NET GAME list. Fixed with a small platform-aware helper that uses `cmd.exe`-correct quoting on Windows; no behavior change on Linux/macOS.

## v2.4.105

- **Per-player platform, input-device, and country badges.** Other players in a network match now see a small colored badge beside each name showing their OS (Windows/macOS/Linux/Android/iOS/browser) and, per round, whether they're shooting with keyboard, mouse, touchscreen, or gamepad — in the lobby sidebar, on the live boards, and in the post-round stats table. Chips, not OS logos: the recognisable marks are trademarks, and nothing recognisable survives at this UI's ~9px badge size anyway. Both also reach a server's Discord relay if one is running, alongside a new country flag derived from the same IP-geolocation lookup already used for the lobby's world map — country only, never the finer coordinates behind that map, and Discord-only: no in-game UI shows it. All three are self-declared by the client and never gate anything, the same trust posture the existing `BOT` flag already has. The client keeps advertising protocol `FB/1.3` in its own commands and gates the new `PLATFORM`/`COUNTRY` commands on the *server's* advertised minor instead, so a client running this update still works against a server that hasn't been redeployed yet. See `CLAUDE.md`'s "Per-player platform, input-device and country tags" and the updated privacy policy.

## v2.4.104

- **Discord round-result alerts now include a win-count bar chart.** Every round's Discord message gets a small monospace chart of each player's wins so far, leader first — scaled against the room's win-count limit ("First to 5", `current/limit`) when one is set, or against whoever currently leads otherwise. No image, no attachment — just plain text, so it costs no new dependency. Omitted on round 1 (nobody's won yet) and in 1-player rooms, where it would carry no information.

## v2.4.103

- **Online tournaments** — single-elimination brackets for 4–16 human entrants, byes for non-power-of-two counts up to 16, best of three per match. Create one from the online lobby's **Create Tournament** row, or join one already in progress — open tournaments now list directly alongside game rooms instead of needing a separate browse screen. A "Configure ruleset" step lets the organizer set game mode, attack bubbles, chain reactions, aim guide, and colors for the whole bracket before creating it, applied identically to every match. Leaving or disconnecting mid-tournament forfeits the current and any future match. Conflicting result reports leave a match **disputed** until a server operator resolves it — see `SetupServer.md`'s "Online Tournaments" section.
- **Fixed two bugs found in live testing of tournaments above.** Winning the first round of a match used to disconnect the loser and force them to forfeit every remaining round of the bracket — a mismatch between the client (which expected up to five rounds per room) and the server (which tears a room down and opens a fresh one after every single round). And four of the five ruleset options an organizer could configure above — game mode, chain reaction, aim guide, and colors — were silently discarded in favor of fixed defaults (Classic, off, off, 8) at the start of every match regardless of what was actually picked; only attack-bubble mode ever took effect. Both are fixed: rooms and rounds now agree 1:1, and the organizer's chosen ruleset actually applies.
- **The privacy policy now names Solina AI LLC as the publisher and data
  controller for the Google Play build** (effective date moved to
  September 11, 2026). It previously said the project had "no company behind
  it", which stopped being accurate once the app shipped under an
  Organization Play Console account -- and a policy that contradicts the
  publisher shown on the store listing is the kind of mismatch an ad or store
  review reads. The substance of what the app collects has not changed; the
  game remains GPLv2 and the company claims no ownership of the original
  artwork or music. Contact stays the public issue tracker, deliberately:
  there is no support email, and answers there are visible to the next player
  with the same question.
- **The production server's port 443 now serves the project website to
  browsers** instead of answering them with an HTTP 426. WebSocket game
  traffic is dispatched on the `Upgrade` header exactly as before. The pages
  are generated from the same markdown sources GitHub Pages publishes, so the
  two cannot drift apart, and they are baked into the nginx image -- which
  means page changes ship on a `--build`, and `tools/update-server.sh` now
  rebuilds `nginx` alongside `fb-server` and `discord-relay` rather than
  relying on the cert relink's restart.

## v2.4.102

- **The online lobby's "Join our Discord" row moved to the bottom of the
  "Online" sidebar, and its label shortened to "Join Discord".** It used to
  ride along at the end of the room-browser's "Game rooms" list, where a
  growing room list could push it off screen -- exactly the player most
  likely to want it (looking for company) is the one who'd scroll it out of
  view. It now sits in a pinned section at the bottom of the sidebar that
  already lists free/online players, the same idea as the NET GAME server
  list's own pinned "Community" section: reserved space so player rows never
  draw underneath it. Purely a lobby-screen change -- the separate NET GAME
  server list's own "Join our Discord" row is untouched.

## v2.4.101

- **Discord alerts for round results** — game mode, who won (or that it was
  a draw), and the full player roster, posted once per round from the same
  `F` opcode the server already relays to clients on round-end. Deliberately
  per-round rather than per-match: detecting a "final match" server-side
  would mean replicating the client's own win-count comparison, which
  desyncs the moment it changes mid-room or a player leaves and rejoins.
  The winner name is exactly the reporting client's own claim — never
  validated server-side, same as it always wasn't — while the roster is
  the server's own bookkeeping and can't be forged the same way. Does not
  post the departure-inferred win/loss already tracked for stats purposes,
  since a rage-quit and a dropped connection are indistinguishable there
  and misattributing an outcome to a named player publicly would be worse
  than not posting one.

- **Round results now thread per room in Discord**, instead of one flat
  message per round, when an operator configures a Discord bot
  (`DISCORD_BOT_TOKEN` + `DISCORD_CHANNEL_ID`) alongside the existing
  webhook. A room's first result opens a thread named after the room;
  every later round for that room replies into it. This needs a bot, not
  just a webhook: Discord's webhook API can only create a new thread when
  the webhook's own channel is a forum/media channel, which would conflict
  with sharing an ordinary text channel with join alerts. Leaving the bot
  variables unset keeps posting flat, exactly as before. See
  `SetupServer.md`'s "Round-result alerts" section for setup.

- **The full server name can now show in Discord independent of `-n`'s
  12-character cap.** `fb-server`'s own `-n` flag is capped at 12 characters
  and a restricted charset for legacy in-game/server-list reasons — a
  server whose real name is longer (a full domain, say) had no way to show
  that name in Discord without violating that cap in-game too. Setting
  `DISCORD_SERVER_NAME` on the relay overrides only what Discord shows,
  leaving `-n` and everything players see in-game untouched.

## v2.4.100

- **Discord join alerts now fire when a player connects, not when a second
  player joins their room.** The v2.4.99 hook only reached `add_player()`,
  which `JOIN` alone triggers — connecting fired nothing, creating a room
  fired nothing, and the one alert a session produced announced whoever
  arrived *second*, by which point the two players had already found each
  other. It now fires from the first accepted `NICK`, the moment a
  connection becomes visible to everyone in the lobby — the player it
  should summon company for, alone in a room they just opened, is no
  longer silent. A rename and a reconnect that evicts its own stale ghost
  are both filtered so neither re-announces.

- **The alert no longer includes the joining player's approximate
  location.** It now carries only a nick and the server's name. The
  location came out because the game itself started advertising the
  Discord channel to players (below), and a channel the game recruits
  people into is not a place to put every joiner's whereabouts — that
  was fine for a private, operators-only channel, wrong for a public one.
  `docs/PRIVACY_POLICY.md` and `server/discord-relay/README.md` describe
  what an operator running a genuinely private channel can restore and
  how.

- **"Join our Discord" — a new row on the NET GAME server list and in the
  online lobby**, opening the community Discord in the player's browser.
  It's a fixed invite compiled into the client, not something a server or
  the public server list can point anywhere — an invite arriving over the
  wire would let any operator redirect players to a Discord of their
  choosing from inside the game's own UI.

- **Fixed GitHub Releases publishing with zero downloadable files**, true
  of every release back to at least v2.4.93. Two independent causes: the
  checkout step ran after the artifact download and wiped it (`checkout`
  defaults to `clean: true`), and the release step's file list still
  carried directory prefixes that predated flattening the artifacts to
  the workspace root. Neither failure was visible in CI, since a release
  step logs "no file matched" as a warning and still exits 0 — a
  verification step now hard-fails the build instead when a platform that
  built successfully left no file behind.

- **Fixed the Docker server image failing to build from a clean clone.**
  `server/CMakeLists.txt` reads the project version from the repo root's
  `CMakeLists.txt`, a path the Dockerfile never copied into the build
  context — a missing-file read is a hard CMake error, not a fallback, so
  the image's build step exited non-zero. Only ran in production at all
  because of an uncommitted local fix on the deploy host that had never
  made it back upstream.

- **A containerized server now names itself explicitly** instead of
  falling back to the container ID, which changed on every rebuild and
  was what both the public server list and Discord alerts showed in its
  place. Set via `FB_SERVER_NAME` in `docker/.env`; `SetupServer.md` and
  `CLAUDE.md` both document the real constraint behind it — `fb-server`'s
  `-n` caps at 12 characters and refuses to start at all past that,
  which under `restart: unless-stopped` is a crash loop, not a warning.

- **Fixed the Discord relay failing to deliver anything at all when run
  with a stock Python install.** `urllib`'s default User-Agent
  (`Python-urllib/3.x`) is rejected outright by Discord's edge WAF with a
  bare 403 on every request — indistinguishable in the relay's own log
  from a genuinely bad or revoked webhook URL.

## v2.4.99

- **Replaced "follow a server" push notifications with Discord join
  alerts.** The old feature let a player follow a server and be pushed a
  notification when someone joined it, which needed an APNs/FCM relay,
  Firebase credentials, and per-platform push plumbing on both iOS and
  Android. It is gone in its entirety — the server-side registry, the relay
  sidecar, the lobby follow toggle and its `F` key, the star rows in the
  server list, and the Firebase dependency and `POST_NOTIFICATIONS`
  permission on Android. The iOS app now needs no custom entitlements to
  codesign.

  In its place is a server-operator feature. A server can post a message to
  a Discord channel whenever a player joins a room, carrying the player's
  nick and — when their client has reported one — a map link to their
  approximate location. The joining player's IP is deliberately never
  included in the message. This is opt-in per operator and does nothing
  unless they configure a webhook; players need no client update and see no
  change in game. See `SetupServer.md` and
  `server/discord-relay/README.md`.

## v2.4.98

- **Actually fixed background music not looping** (v2.4.97's fix was
  incomplete — thanks to [#59](https://github.com/dchau360/frozen-bubble-sdl3/issues/59)
  for tracking down the real cause). The loop count was being set with
  `MIX_SetTrackLoops()` *before* `MIX_PlayTrack()`, but starting a track
  with `MIX_PlayTrack(track, 0)` resets it to its default parameters,
  silently overwriting that loop count back to zero (no loop) — so music
  still stopped after one play-through. The loop count now goes through
  `MIX_PlayTrack`'s own properties (`MIX_PROP_PLAY_LOOPS_NUMBER`), which is
  the API's documented way to request it.

## v2.4.97

- **Fixed background music stopping after one play-through instead of
  looping** (reported in [#59](https://github.com/dchau360/frozen-bubble-sdl3/issues/59)).
  Music was loaded in a streamed (non-predecoded) mode that isn't seekable
  enough for SDL3_mixer's infinite-loop track to actually loop, so it
  silently stopped at the loop point instead -- five minutes and change
  into a 1-player game, matching `frozen-mainzik-1p.ogg`'s length. Music
  is now predecoded into memory so it loops like the original Perl version.

## v2.4.96

- No player-visible change beyond v2.4.95 below. `v2.4.95`'s tag build
  failed CI (GCC rejected a `constexpr` function that called a non-`constexpr`
  helper -- `LocalMPRowsAfterMode` calling `GameModeCountsPops`, caught only
  by the Linux jobs' stricter compiler) and never shipped, so this release
  carries the same v2.4.95 changes plus that fix.

## v2.4.95

- **Added two new multiplayer game modes: Race and Timed.** Race is first to
  pop a target number of bubbles (50 by default, host-adjustable); Timed is
  most bubbles popped when a clock runs out (30 seconds by default,
  host-adjustable). Both are available anywhere Classic and Clear Mode were,
  local or network, and both support teams -- a Timed round is won by
  whichever side's *combined* pop total is higher, while Race only ends when
  one player individually reaches the target (the win still extends to their
  team once it does). A tie at the Timed buzzer is a draw crediting nobody.
  An eliminated player sits out the rest of the round while everyone else
  keeps playing.
- **Added a live per-player popped-count HUD**, anchored beside each
  player's own next-shot bubble so it reads as part of their own shooter: a
  running total in every mode, the count against the target in Race
  (`Pop 5/50`), and a countdown in Timed. The current leader is highlighted
  in gold.
- **Round-end win banners now appear for every mode, not just Clear Mode** --
  Race shows "First to Pop!", Timed shows "Time's Up!", Classic and a
  last-team-standing win show a plain "<Name> Wins!". The banner and the HUD
  text both got a bolder, outlined, higher-contrast treatment so they stay
  legible over a busy board.
- **Fixed the network room's per-player setup grid (Max colors, Row
  collapse, Aim guide, Team) rendering with invisible/black text** on its
  dark background -- the grid's text cells had never had a color assigned.

## v2.4.94

- **Fixed unrelated server replies being able to create a phantom game room.**
  NICK, CREATE, JOIN, and notification-probe confirmations now match the
  command echoed by the server instead of accepting any successful reply.
- **Reduced idle team-picker text texture uploads from 55 to 5 per frame** in
  the measured six-player room by caching the repeated player and team-choice
  labels with fixed shared fonts.

## v2.4.93

- No player-visible change. `v2.4.92`'s tag build failed CI (two
  pre-existing bugs its Linux sanitizer job caught for the first time:
  a memory leak on leaving a game room, and a rare crash if the board
  emptied at the exact instant a shot was fired) and never shipped, so
  this release carries the same v2.4.92 changes plus both fixes.

## v2.4.92

- **The game no longer freezes while connecting to a server, joining a
  room, or starting a network match.** Every one of those used to block
  input and rendering outright -- a single ENTER on "connect" could freeze
  the window for up to ~30 seconds with no spinner, no cancel, and no
  repaint, and macOS would mark it "not responding". Connecting now shows a
  live "Connecting..." indicator with a cancel button (ESC, or tap), reachable
  the same way from keyboard/gamepad and touch/mouse, while the game keeps
  rendering and responding to input throughout.
- **Fixed every round after the first in a network match pausing for several
  seconds before starting.** Round 1 always started promptly; round 2 onward
  silently sat out a multi-second timeout every time, on every platform.
- **Fixed a stalled or misbehaving player's connection being able to freeze
  the game for everyone else in the room.** The server used to write game
  data to each connection with a single blocking call; one player with a
  frozen client or a bad connection could back that up and stall delivery to
  every other player until it cleared. The server now queues and drains
  output per-connection instead, and drops a connection whose backlog grows
  unreasonably large or old rather than letting it hold up the room.

## v2.4.91

- **Fixed a crash when quitting with ESC on macOS and other SDL_ttf
  platforms.** The FPS overlay's font was being closed after SDL_ttf had
  already been shut down, leaving FreeType cleanup with an invalid library
  handle. The overlay now releases its font and texture before SDL teardown.

## v2.4.90

- **Added Arcade Mode**, a toggle in the 1-player submenu. When it's on,
  dying in a classic solo game sends you back to Level 1 with your score
  reset to 0, instead of just retrying the level you lost on. Off by
  default; turning it on shows a confirm dialogue explaining the effect
  before it takes hold.
- **Moved "Upload highscore stats" from the Keys/Settings panel into the
  1-player submenu**, next to Arcade Mode. Turning it on now also prompts
  for a nickname (pre-filled if one is already saved) so uploaded stats
  don't silently show up as "Anonymous".
- **Fixed the 1-player submenu's new toggles not responding to taps** on
  touchscreens -- they worked from a keyboard/gamepad but had never been
  registered as tap targets.
- **Fixed the nickname field rejecting all typed input and Backspace**
  when setting a nickname from the 1-player submenu's stats-upload prompt.
- **Fixed no way to move keyboard/gamepad focus onto a dialogue's "Cancel"
  or "Skip" button.** The Arcade Mode and Upload-stats confirm dialogues,
  and the nickname Save/Skip prompt, answered only to a direct ENTER or
  ESC keypress with no visual indication of which button that would
  activate. LEFT/RIGHT (or Tab) now move a visible highlight between the
  two buttons, and ENTER activates whichever one is highlighted; ESC
  still cancels/skips outright as a shortcut.

## v2.4.89

- **Fixed Backspace corrupting accented letters, CJK, and emoji in text
  fields.** Chat, lobby chat, nicknames, usernames, and high-score names all
  deleted exactly one *byte* per Backspace instead of one character, so any
  multi-byte UTF-8 character lost its trailing byte(s) and left an invalid
  partial sequence in the buffer. Backspace now always removes one full
  character.
- **Fixed gameplay/menu input getting stuck on after unplugging a
  controller.** Disconnecting a gamepad while a button was held (or the
  analog stick was still pushed) never released that input -- a shooter
  could keep moving or firing, or a menu cursor kept scrolling, with no
  controller attached at all. A disconnect now releases everything that pad
  was still holding.

## v2.4.88

- **Fixed a browser-tab freeze in WASM network games, traced to corrupted
  game messages.** Reported as "game freezes... needs refresh of browser" in
  a network game; browser console output captured mid-freeze showed a
  smoking gun -- `Unknown game message type: B`, an opcode that has never
  existed in this protocol. The WASM build's WebSocket receive handler
  assumed each `onmessage` event handed it one or more *complete*
  newline-terminated protocol lines, but a WebSocket message boundary isn't
  a protocol-message boundary: the `websockify` TCP<->WebSocket bridge can
  split one logical line across two events (especially likely during a
  chain reaction's burst of single-line malus messages, exactly the kind of
  moment the freeze was reported around), or coalesce several into one. A
  split line's leftover fragment got parsed as if it were already complete,
  corrupting the very next {sender ID}{opcode} byte pair read on the
  following event -- silently desyncing or, worse, feeding garbage into
  game-state parsing capable of hanging the single-threaded WASM main loop.
  The native TCP client already buffers a trailing partial line across
  `recv()` calls for exactly this reason; the WASM WebSocket path now does
  the same.

## v2.4.87

- **Fixed the mini-board attack flash not showing in 3-5 player games.**
  Sending malus is supposed to flash a yellow border around whichever
  opponent's mini-board you just hit, but the render code that draws it only
  ever checked for more than 5 players -- so in the much more common 3-5
  player case the flash timer got set on every attack and then silently sat
  there, never drawn and never counted back down. Now uses the same "is this
  a mini-board" check every other opponent-board visual in the game already
  uses, so it shows for 3-5 player rooms the same as it always did for
  battle-royale-sized ones.

## v2.4.86

- **Fixed single-player score carrying over after death instead of
  resetting.** Classic solo campaign has always let score accumulate across
  levels as you clear them within one life -- but dying and retrying the
  level you just lost on kept that same accumulated score instead of
  starting the new attempt at 0. Losing ends the life; the retry is a new
  one, and now starts scored at 0 like it should.

## v2.4.85

- **Fixed team choices still vanishing in a >5-player room where fewer than
  6 players actually joined.** Reported directly, with a precise repro after
  v2.4.84 didn't fix it: create a 20-player room, Clear Mode, 4 bots, Auto 3
  teams, start -- still no team stats. The room's *cap* (20) and its *actual*
  player count (5: one human + 4 bots) disagreed about where team choices
  live. The Set Teams page decides where to store a choice by the room's cap
  (>5 uses a nick-keyed map so it scales past the old 5-slot grid); starting
  the game decided which of the two to read back by the actual number of
  players who joined instead -- the same two numbers that, in an ordinary
  <=5-cap room, always happen to match. A 20-cap room with only 5 actual
  players broke that assumption: every team choice landed in the nick-keyed
  map, but the game read from the untouched 5-slot grid, so every player
  started as no-team regardless of what Auto 3 had just set. Now both sides
  key off the same room cap.

## v2.4.84

- **Fixed team assignment silently vanishing in network games.** Reported
  directly with a screenshot: 4 bots + Auto 3 in Clear Mode showed no team
  colors and no TEAM TOTALS row in the post-round stats at all. Root cause
  was in NewGame() itself, not the crediting/rendering logic fixed in
  v2.4.83 -- team choices are stored indexed by the room's own player-join
  order, but a network game already remaps colors, compression and aim-guide
  from that join order to each player's actual board (they don't always
  match: your own board is always shown first regardless of which seat you
  actually hold, and everyone else is seated by connection id, not join
  order). Team was the one setting that remap never covered, so a board
  could silently end up reading a completely different player's team, most
  often landing on "no team" once a room's bot seating stopped lining up
  with join order -- which a bot-heavy room hits often. Now remapped the
  same way the others already were.

## v2.4.83

- **Fixed the "Board Cleared!" banner not crediting the team.** Reported
  directly: winning by clearing your board in Clear Mode with teams set
  didn't attribute the win to the team. The underlying win-crediting (win
  counts, the round stats table's TEAM TOTALS, the lobby match summary) was
  already correct in every mode -- the banner itself just named whichever
  teammate happened to sit at the lowest player slot instead of the one who
  actually cleared their board, and never said "Team" at all. It now names
  the real winner and reads "Team N Wins!" when they're on one.
- **Added an "Auto: NONE" button to the Set Teams page**, next to Auto
  2-5 -- resets every occupied seat back to a free agent in one tap,
  undoing any Auto/manual assignment.
- **Editor-only fix**: clangd (inline diagnostics in supporting editors)
  had no compilation database, so it misreported real SDL3 headers and
  parts of the standard library as missing on nearly every edit. No effect
  on the actual build; if you use such an editor, reconfigure
  (`cmake -B build`) to pick up the fix.

## v2.4.82

- **CI fix, no gameplay change.** v2.4.81's Linux (ASan/UBSan) and Linux
  (AppImage) builds failed their test suite -- the HELP-box navigation fix
  in that release made the HELP box a real stop in the room's Up/Down
  cycle, but a pre-existing test still expected the old, direct jump from
  the last settings row straight to the header's "Set Teams" button and
  never accounted for the new intermediate stop. Because those two Linux
  jobs failed, the release policy that blocks shipping on a red
  ASan/UBSan run also blocked the itch.io deploy, so v2.4.81 went out
  missing its Linux build and its web build never updated. Fixed the
  test to match the shipped (and on-device-verified) behavior; this
  release is otherwise identical to v2.4.81.

## v2.4.81

- **Fixed the room's HELP box being unreachable by Up/Down navigation.**
  Reported directly: arrow-key users could never highlight or reach it at
  all, since it sat outside the settings list entirely -- the only way in
  was tapping it or pressing F1 blind. It's now a real stop in the Up/Down
  cycle, between the last settings row and the header's "Set Teams" button,
  for host and joiner alike.
- **Gamepad had no way to open the HELP guide at all**, in net play or
  Local Multiplayer -- only F1 on a keyboard could. Gamepad Y/North now
  triggers the same guide.

## v2.4.80

- **Fixed illegible text on the Set Teams screen.** The full-screen team
  picker never painted its own backdrop before drawing its translucent
  panel, unlike every other full-screen page -- so whatever screen it was
  opened from (the game room) showed straight through, and the two pages'
  headers landed on the same spot and merged into unreadable text ("SET
  TEAMS" over "GAME ROOM"). It now paints a fresh backdrop first, like the
  rest.

## v2.4.79

- **Fixed the same team-picker disconnect bug from v2.4.78 for large network
  rooms (6+ players).** That release fixed it for rooms of 5 or fewer by
  removing redundant sync traffic; a bigger room's "Auto 2/3/4/5" buttons
  still sent one sync message per player, since that traffic genuinely was
  needed there -- meaning a single tap in a room full of bots could still
  trip the server's spam protection. Auto-balancing teams in any room size
  now sends one combined message instead of one per player.

## v2.4.78

- **Fixed a bug where hosting a network game with bots and cycling through
  the team picker's "Auto 2/3/4/5" buttons could get you disconnected from
  the room.** Each tap was sending one extra chat-style message per player
  in the room to keep everyone in sync, on top of the room-settings update
  that already did the same job by itself -- redundant traffic that, with
  several bots in the room, could trip the server's spam protection after
  only a few taps. Auto-balancing teams no longer sends that redundant
  traffic at all.

## v2.4.77

- **Completed the text-rendering cache from v2.4.76 for busy multiplayer
  screens.** The previous release's cache still gave away its benefit
  wherever one texture object was reused to render several different lines
  in the same frame -- per-player scores, targeting indicators, chat lines,
  and every cell of the post-round stats table and royale HUD. Each of those
  now keeps its own cached texture per player, line, or cell, so unchanged
  text stays cached on those screens instead of being rebuilt every frame
  regardless of whether it actually changed.

## v2.4.76

- **Reduced repeated rendering work for dynamic text.** Textures are now reused
  until the text, font, style, color, wrapping, or renderer changes, avoiding
  continuous font rasterization and GPU texture uploads for unchanged scores,
  player names, chat lines, and statistics.
- **Reduced logging overhead during gameplay.** Routine protocol and board
  traces now use debug priority, normal log writes are buffered, and warnings
  and errors still flush immediately. Set `FROZEN_BUBBLE_DEBUG=1` to restore
  detailed traces when diagnosing a problem.

## v2.4.75

- **Teams are now a per-player setting in every game mode.** The separate
  "Teams" game mode is gone -- the mode row now just toggles Classic and
  Clear -- and any player in any room can join a team (1-5) or stay on no
  team at all. A player on no team is always their own faction, so rooms
  where nobody picks a team play exactly like the old free-for-all.
- **The Set Teams page gains auto-balance and click-to-cycle.** Hosts get
  Auto 2/3/4/5 buttons that round-robin every seat across that many teams,
  and tapping a player's name (not just the colour swatches) cycles their
  team, including back to no team.
- **Keyboard navigation now reaches the Set Teams button.** Up/Down wrap
  through the header's "Set Teams" button and Enter opens the picker, for
  host and joiner alike -- previously it was reachable only via the [A]
  hotkey or touch.

## v2.4.74

- **Fixed a crooked row 2 in the highscore thumbnail grid.** The previous
  release's fix still carried a `-20px` left-shift for row 2's thumbnails,
  inherited from the older buggy layout formula it replaced. That made row 2
  sit visibly left of row 1's columns, and since the score-text position
  formula had no matching shift, row 2's text also drifted further right of
  its own thumbnail the further right the column (up to 23px by the last
  column). Removed the shift entirely so both rows share the same per-column
  x -- the grid now lines up cleanly, with each entry's text sitting
  correctly under its own thumbnail.

## v2.4.73

- **Fixed highscore score-text position for entries 6-10.** The previous
  release's highscore grid-alignment fix only corrected the mini-screenshot
  thumbnail positions. The score *text* (level and time) for each entry is
  positioned by a separate formula in `CreateLevelImages()` that had the same
  class of bug -- it split rows at the wrong boundary and never wrapped the
  column back to 0 for row 2, so with 6+ local highscore entries the 6th
  entry's text rendered clipped against the screen edge and the 7th-10th
  entries' text rendered entirely off-canvas. All 10 mini-screenshots showed
  correctly, but only the first 5 entries had visible score text. Now uses
  the same row/column layout as the thumbnail positions.

## v2.4.72

- **Classic solo score now accumulates across levels within a life.**
  Previously `ReloadGame()` reset score to 0 on every level transition,
  matching the original Perl's per-round reset -- but that meant clearing
  levels no longer built toward a running total. Score now carries forward
  across level clears (and retries after a loss) for the default classic
  single-player campaign specifically; local multiplayer, network games,
  `mp_train`, and random-levels mode are unchanged and still reset score
  per round.
- **Fixed a highscore-screen grid alignment bug.** Whenever the local
  highscore table held 6 or more entries, the 6th entry (index 5) rendered
  far off to the right of the screen instead of in row 2's leftmost column
  -- a pre-existing bug in the tile-position formula, which split rows
  inconsistently between its horizontal and vertical halves.

## v2.4.71

- **Opt-in highscore stats upload, and separate keyboard/mouse local
  highscores.** Classic solo play can now optionally report a run's score,
  level, and play time to a community leaderboard when it ends in a loss --
  off by default, with a settings row and a confirmation popup that names
  exactly what gets sent (a nickname or "Anonymous", a random per-device id,
  score, level, play time) before it's ever turned on. No OS username is
  ever sent, the upload runs over HTTPS on a background thread so a slow or
  unreachable host can't stall the game, and it now posts from every
  platform (desktop via `curl`, Android via a JNI call, iOS via
  `NSURLSession`, WASM via `fetch()`) instead of desktop only. Separately,
  local classic-solo highscores are now two independent tables -- keyboard/
  gamepad and mouse/touch -- rather than one shared table, with the input
  method locked at game start (switching mid-run disqualifies that attempt
  from both) and two tappable tabs on the score screen to switch between
  them.

## v2.4.70

- **Swipe left to quit now works on the WASM/itch.io build.** Native touch
  already supported it; WASM's in-game touch handling used a different event
  path entirely (`MOUSE_BUTTON_DOWN` only, since Emscripten synthesizes both
  a `FINGER_UP` and a `MOUSE_BUTTON_DOWN` for one tap, and using both would
  double-fire) and never tracked a press/release pair to classify a swipe
  against. Added WASM-only press/release tracking alongside the existing
  fire-on-down handling so a long, mostly-horizontal leftward swipe now
  injects Escape there too.
- **Xcode-generator iOS builds can now actually be signed, and their app
  icon compiles correctly.** `CMakeLists.txt` hardcoded
  `CODE_SIGNING_ALLOWED NO` for every Xcode-generator build, unconditionally
  -- even though `docs/IOS.md` documents using the Xcode generator with
  Xcode-managed signing as a supported way to get an installable `.app`.
  Gated it behind a new `FB_IOS_XCODE_MANAGED_SIGNING` CMake option
  (off by default, so `tools/build-ios.sh` and CI are unaffected). Separately,
  the post-build steps that copy game assets into the bundle and compile the
  app icon asset catalog relied on `$<TARGET_BUNDLE_CONTENT_DIR:>`, which
  can't resolve at CMake-configure time under the Xcode generator (the
  platform is chosen inside Xcode, per build) -- CMake deferred it to a
  shell `${EFFECTIVE_PLATFORM_NAME}` reference, but `VERBATIM` escapes the
  `$` before it reaches the shell, so the reference never actually expanded.
  That silently wrote assets into a bogus, literally-named
  `Debug${EFFECTIVE_PLATFORM_NAME}/` directory instead of the real `.app`,
  and the real bundle's `Info.plist` never got `CFBundleIconName`/
  `CFBundleIcons` merged in, failing the build with "CFBundleIconName
  missing from Info.plist". `tools/ios-appicon.sh` and the new
  `tools/ios-copy-assets.sh` now read Xcode's own `BUILT_PRODUCTS_DIR`/
  `WRAPPER_NAME` from their inherited process environment instead, which
  Xcode always sets correctly regardless of how CMake escaped the argument
  list; Ninja builds (unaffected by any of this) keep using the
  CMake-resolved path as before.

## v2.4.69

- **Android now needs Android 6.0 (minSdk 23), and every Google SDK is
  current.** Play Console flagged `androidx.fragment:fragment:1.1.0` as
  outdated. That version was never chosen -- AdMob and Play Billing pull it
  in transitively and still declare 1.1.0 as their floor even in their
  newest releases, so nothing in the build had ever asked for anything
  better. Fixing it properly meant clearing the same wall Google put in
  front of its whole SDK line: AdMob, Play Billing and AndroidX all require
  minSdk 23 in their current releases. So the floor moves from 21 to 23,
  and AdMob (23.3.0 → 25.4.0), Play Billing (7.1.1 → 9.1.0) and
  `androidx.fragment` (1.1.0 → 1.9.0) all move to current. The cost is
  Android 5.0 and 5.1, around 2% of Android devices and none of this app's
  -- it had not gone public on Play when this changed, so no existing
  install is stranded.

## v2.4.68

- **One shared app icon across every build.** All five platforms (iOS,
  Android, Linux, Windows, WASM) now derive their icon from the same
  source image -- two in-game penguins on an icy background -- generated
  by a single `tools/make-app-icons.py` script instead of three separate,
  drifting sources. macOS also gets an actual `.app` bundle icon for the
  first time; it never had one, so the DMG's app showed a blank generic
  icon.

- **The 1 player sub-menu's five options are legible now.** They used to be
  hand-lettered "carved wood" labels baked into small PNGs, and the wood
  grain behind the letters made them hard to read at the panel's size. All
  five now render at runtime in clear outlined type, the same technique the
  MENU STYLE themes already use. Along the way this turned up a real content
  bug: Local Multiplayer's label art was a byte-for-byte copy of Multiplayer
  Training's, so both rows read "MULTIPLAYER TRAINING" -- that's fixed too.
  The panel's old shimmer animation on the active row is gone; it was built
  around the baked art and doesn't carry over to freshly rendered text, so
  the active row is now signaled with a highlighted plate and warm text
  instead, matching how the title screen's own menu rows show selection.

## v2.4.67

- **A fresh install now opens on the Slate menu style, not Classic.**
  MENU STYLE still remembers whatever you pick after that, same as
  before -- this only changes the very first launch's starting point, and
  what an unreadable or corrupted settings file falls back to.

## v2.4.66

- **The CHANGE KEYS row now reads SETTINGS in the four new menu styles.**
  The panel it opens calls itself CONTROLS & SETTINGS and covers game
  speed, sound, mouse/touch aim and fullscreen as well as key bindings, so
  the old name undersold it. Classic keeps CHANGE KEYS -- that label is
  painted into the original artwork.

## v2.4.65

- **New: MENU STYLE, an eighth row on the title screen, restyles the menu.**
  Press it to cycle five looks -- Classic (the original artwork, untouched),
  Clear (the same plates with clean type instead of the hand-lettered
  labels), Slate, Ice and Pop. The original labels were bitmaps baked at
  640x480 and had gone soft on modern displays; the four new styles draw
  their type at runtime from Fredoka and Baloo 2 instead, so it stays sharp
  at any window size. Your choice is saved and comes back next launch.

## v2.4.64

- **New: hosting a network game now remembers your room settings.** Chain
  reactions, single-player targetting, victories limit, clear mode, attack
  mode, team mode/count, bot skill, and room size all carry over to the
  next room this device creates -- including after quitting and
  relaunching the app -- instead of resetting to the game's hardcoded
  defaults every time you host.

- **Fix: typing a space did nothing in chat or nickname fields on the
  browser build.** Confirmed on desktop itch.io -- every other character
  worked, but Space was silently dropped in in-game chat, lobby chat, and
  while entering a username or nickname. Emscripten's SDL3 port never
  delivers a space through the normal text-input event on this platform;
  Space is now appended directly on keydown as a targeted workaround,
  browser build only.

## v2.4.63

- **New: "Attack bubbles" is now three-way -- ON, OFF, or Blockable.** Blockable
  makes the attack you just earned pay down whatever is still queued
  against you, sending only the surplus onward. It cannot go negative:
  blocking more than you owe empties your queue and sends nothing rather
  than banking credit for the next wave, and only bubbles still queued can
  be blocked -- once one has started falling it is committed and will land.
  A "Blocked -N" toast shows when it happens. Available in both the online
  game room and local multiplayer.

  On the wire, `DISABLEMALUS` keeps its original 0/1 meaning and the third
  state rides alongside it in a new `MALUSCANCEL` field, so a client built
  before this still reads on-vs-off correctly; it simply does not cancel.

- **New: a HELP box opens a full settings guide, on both the online game
  room and the local multiplayer panel.** It sits at the right-hand end of
  the Bot skill row on each, and F1 opens it from either screen. In a room
  it is there for joiners as well as the host -- a joiner cannot change the
  settings but still has to play by them.

  Each screen gets its own page rather than one page with parts hidden,
  because the rule that matters most differs between them. Online, an
  attack is split evenly among all living opponents -- until six or more
  are alive, at which point it goes to a single opponent instead, since
  splitting would multiply one pop into an attack on up to nineteen boards
  at once. Locally, an attack is not divided at all: every living opponent
  receives the full count, which is the original game's local rule and
  makes a big local match considerably more violent than an online one of
  the same size. One shared page would have stated one of those wrongly.

## v2.4.62

- **Fix: tapping Start more than once in an online lobby could autofire a
  shot into the round.** A local game starts synchronously, too fast for
  an extra tap to matter, but an online game waits on a server round-trip
  between the tap and the round actually starting -- long enough for an
  impatient second tap to still be sitting in the input queue when the
  screen switches to the game, where it was misread as the first shot.
  Queued pointer input is now discarded at that transition, and the Start
  row itself is debounced against repeat taps while a request is already
  in flight.

## v2.4.61

- **Fix: Android phones and tablets were each locked to one screen
  orientation instead of rotating with the device.** A tablet stayed
  landscape and a phone stayed portrait no matter how it was held.
  Android only grants real rotation when the window is both resizable
  and has every allowed orientation named at once; the window was
  never created resizable, so the OS picked one orientation at startup
  and never revisited it. Both device classes now rotate freely, the
  same as iOS already does -- TV boxes are unaffected and stay
  landscape-locked.

## v2.4.60

- **Fix: a player who had already lost a round could keep firing bubbles.**
  Reported live in online multiplayer -- the board was frozen and the
  round had moved on for everyone else, but mouse/touch clicks still
  launched bubbles. Keyboard and gamepad already stopped for a player
  who had lost; mouse/touch aim and fire went through a separate path
  that skipped that check entirely.
- **Fix: a bot rejected when joining a room could sit invisibly stuck.**
  If the server ever turns away a bot's attempt to join a room (the
  room wasn't ready yet, was full, or the name collided), the bot's
  connection stayed open with no indication anything had gone wrong --
  it would show as connected in the general lobby while never actually
  appearing in the room. The client now notices the rejection, drops
  the bot, and tells the host why.

## v2.4.59

- **Fix: the WASM build showed a permanent black screen on some Android
  devices** (confirmed live on a tablet with a fractional device pixel
  ratio, in both Chrome and Brave, via itch.io and locally). The game
  itself ran completely normally underneath -- menus, input, audio,
  networking all worked -- but SDL's browser backend misjudges the
  canvas size on any device whose CSS pixels don't divide evenly into
  device pixels, sizing the window (and canvas) 0x0 so no pixel ever
  reached the screen. Corrected by re-asserting the game's real
  resolution right after the renderer is created.
- **Network-room bots can now mix difficulty levels.** A bot keeps
  whatever Bot skill was set at the moment it was added to the room,
  instead of every bot in the room being retuned to whatever skill is
  current when the round starts. Change the skill setting between adds
  and a single room can run "bot1-high" alongside "bot2-low" at the
  same time.

## v2.4.58

- **Bot difficulty renamed to Low/Med/High, and network-room bots now name
  their own skill.** The Bot skill row (local multiplayer settings and the
  network room alike) showed "easy/normal/hard"; it now reads Low/Med/High.
  A network room's bots used to get a random numeric suffix ("bot1-482");
  they're now named "bot1-low", "bot2-med", "bot1-high", etc., so the
  roster itself tells the other players what they're up against. Also
  fixes a related bug found while making this change: changing Bot skill
  after bots had already joined the lobby left their nicknames naming the
  skill they joined at, even though the game applies whatever skill is
  current at game-start time to every bot uniformly -- a stale name could
  quietly lie about what a bot would actually play at.
- **Credit where it's due:** the bot AI's shot-scoring model was ported
  from [zepr/fbjs](https://github.com/zepr/fbjs)'s `cpu.js` (GPL-3.0);
  this is now noted in `bubbleai.cpp` and in the README's Credits list.
- **Fix: the bots were too hard, even on the lowest setting.** Reported
  live as still strong enough to beat casual players consistently. Low
  now misses about 4 times out of 5 (was half the time), and a miss no
  longer has a decent chance of landing a near-optimal shot anyway --
  it's now restricted to the worse half of the ranked options. Med and
  High are unchanged.

## v2.4.57

- **Fix: the "Set name" row on the LAN/Net server-list screen was untappable
  by mouse or touch.** It was registered as a stepped row (the "<  value  >"
  look), which made every tap on it send LEFT/RIGHT instead of RETURN --
  but that row has no actual left/right-steppable value, and neither
  server-list screen has a LEFT/RIGHT handler at all, so every tap or click
  silently did nothing. A literal keyboard Enter still worked (it reaches
  the activation code directly, bypassing row taps entirely), which is why
  this stayed hidden until reported live on itch.io: "I can highlight Set
  Name but nothing happens" -- reproduced on both iPhone touch and a plain
  desktop mouse click, ruling out anything touch-specific. The row no
  longer claims to be stepped; a tap on it now activates it like any other
  action row.

## v2.4.56

- **Fix: the WASM mouse-echo debounce could lose a race under load.** The
  browser's synthesized `MOUSE_BUTTON_DOWN` echo of a real touch tap was
  only dropped if it arrived within a fixed 200ms of the tap's own
  `FINGER_UP` -- an assumption that held under light load but not always:
  on a busier frame the echo can arrive later, dispatching as its own,
  independent tap that re-activates whatever row the real tap just
  selected. For a row with no dedicated activation key (the network room's
  Bots count, where a second tap just sends RETURN) that means the row
  re-increments itself with no further tap from the player. Reported live
  on itch.io/iPhone as the Bots row occasionally getting stuck this way --
  intermittently, not every time, exactly what a timing race that only
  loses sometimes looks like. Replaced the fixed window with
  `WasmMouseEchoGuard`, which tracks "does the browser still owe this tap
  its echo" as actual state instead of a clock, so an arbitrarily late echo
  is still recognized whenever it shows up.

## v2.4.55

- **Fix: a tap missing every panel row re-activated the selected row instead
  of doing nothing.** `MainMenu::HandlePanelTap` returned `false` on a miss,
  which the caller reads as "this panel doesn't hit-test taps" and answers
  with its tap-anywhere-to-confirm fallback -- injecting RETURN, which
  activates whatever row is currently selected. On a panel that does
  register rows that turned a miss into an unintended re-activation. The
  network game room's Bots/Bot-skill rows are only 18 logical units tall (a
  couple of millimetres on a phone), so with "Bots" selected, nearly every
  tap aimed elsewhere missed, fell through, and cycled the bot count again
  instead of moving the selection -- reported live as being unable to
  navigate out of the bot-count control. The local multiplayer panel's own
  Bots row hit the identical trap, reported separately as that screen
  feeling "stuck." Neither was the swipe-vs-tap classification fixed in
  v2.4.53/v2.4.54 -- both are the same underlying defect: HandlePanelTap now
  consumes a miss (no selection change, no event) once any row was
  registered, and only falls back to tap-anywhere-to-confirm on a screen
  that registers no rows at all.

## v2.4.54

- **Fix: iOS Safari's own edge-swipe-back could beat the game's.** v2.4.53
  fixed a real bug in the swipe-vs-tap classifier, but that only covers
  touches the game's own handlers actually receive. Mobile Safari has a
  system-level "swipe from the left edge to navigate back" gesture that is
  recognized below the DOM's touch dispatch -- it can claim a leftward drag
  before SDL's finger-down/up handlers ever see it, no matter what the
  page's JS does. The game's own "swipe left to go back" competed for that
  same gesture and lost, which read as the swipe doing nothing. The WASM
  shell template now opts out via `touch-action: none` and
  `overscroll-behavior: none`, the documented way to disable it.

## v2.4.53

- **Fix: swipe-back was too easily swallowed on any stepped row.** v2.4.51's
  fix let a deliberate swipe back still fire on a stepped row, but only past
  a 100-logical-unit drift cap meant to leave room for a full edge-to-edge
  swipe. Every counter/value row (Players, Mode, Victories limit, Bots, Bot
  skill, per-player colors, ...) is a stepped row, and a normal deliberate
  swipe-back on a phone commonly travels only 60-90 logical units -- short
  of that cap. It fell through to the tap handler instead, which reads a
  release on the already-selected row as "activate" -- nudging the row's
  value rather than leaving the screen. Reported live as the "Bots" row on
  itch.io/iPhone feeling stuck: every attempt to swipe back out of it just
  changed the bot count again. The cap is now 60, still comfortably past
  ordinary tap jitter but low enough for a real swipe to clear it.

## v2.4.52

- **Fix: the aim guide display was gittery.** `SDL_GetTicks()` has
  whole-millisecond resolution, so a steady 60fps frame's own measured
  "elapsed" alternates between 16ms and 17ms every single frame -- an
  exact, persistent few-percent oscillation in `deltaScale`, not
  incidental noise. The real bubble's own incremental per-frame movement
  never shows this, but the aim guide re-simulates its entire
  multi-hundred-step preview path from scratch every frame using that
  same raw value, so the oscillation accumulated over the path length
  and visibly shimmered the dotted line every frame even while the aim
  was held perfectly still. The guide now uses a smoothed deltaScale
  that damps that alternation while still tracking a real, sustained
  change (an actual frame-rate drop, or the player changing the
  speed-multiplier setting) within a handful of frames.

## v2.4.51

- **Fix: v2.4.50 broke swipe-back on the LAN/Net screens.** v2.4.50 pinned
  the "Set name" row to the very bottom of the LAN/Net server-list panel.
  That row is a stepped row, and the swipe-vs-tap fix from v2.4.49
  unconditionally suppresses "swipe back" on any stepped row -- a rule
  meant to catch an ordinary tap that drifted a little, not a real swipe.
  With "Set name" now always occupying the bottom of the panel, a
  deliberate edge-to-edge swipe back on iPhone (itch.io) routinely
  released right on top of it, breaking swipe-back there entirely. Back
  is now only suppressed on a stepped row within accidental-tap-drift
  range; a swipe well past that fires Back regardless of what it
  released on.

## v2.4.50

- **Fix: every debug Android build could request a real ad on any
  device.** AdMob's per-device test whitelist (`admob.testDeviceId`) only
  covered devices a maintainer had thought to add ahead of time — anyone
  building from source, or CI, could still trigger a live ad request on
  an untested device. Debug builds now use Google's own published
  always-test AdMob App ID and a Google test ad unit ID
  (`AdsManager`/`BuildConfig.DEBUG`), so every debug build gets guaranteed
  test ads regardless of device; the per-device whitelist is now a
  redundant second layer rather than the only safety net. Release builds
  are unaffected.
- **Fix: "Create Game Room" room size was keyboard-only on touch.** The
  lobby's "Create Game Room  <  N players  >" row's value-adjust split ran
  across the row's own raw midpoint, which sits inside the "Create Game
  Room" label itself, leaving no safe tap target for either creating the
  room or changing its size. `menulist::List` rows can now separate a
  label's own action from the value's own adjust zone, so a tap on the
  label still creates the room while a tap on "< N players >" changes it.
- **Fix: "Set name" in the LAN/Net server lists didn't read as anchored to
  the screen.** It was the row list's own last row, so with few public
  servers listed it landed right under them near the top of an otherwise
  mostly-empty panel. It's now its own fixed "Account" section, pinned to
  the bottom of the panel regardless of how many servers are listed above
  it.

## v2.4.49

- **Fix: an undershot swipe (especially in the game room) could still
  change the currently highlighted setting's value.** v2.4.48 stopped a
  swipe from being suppressed once it traveled far enough, but a vertical
  swipe attempt that falls short of the navigation threshold releases the
  same way a tap does — and since most rows are shorter than that travel,
  it commonly lands right back on the row it started from. Because that
  row is already selected, the "second tap on the highlighted row
  activates it" rule fired, changing the value exactly as if it had been
  deliberately double-tapped (most visible on the game room's Bots/Skill
  rows, but affecting every row type). Activating an already-selected row
  from a release now additionally requires the touch stayed within
  ordinary tap-jitter range; past that it does nothing, whether or not it
  ever cleared the swipe-navigation threshold either.

## v2.4.48

- **Fix: v2.4.47 caused a black screen on iPhone on itch.io.** That
  release's landscape-rotation fix made the canvas-fit logic prefer
  `window.visualViewport` over `window.innerWidth/innerHeight`, reasoning
  that it excludes Safari's toolbar chrome — but `visualViewport` has a
  documented history of misreporting inside nested iframes on iOS Safari,
  and itch.io serves this game inside exactly that. A bad readout at first
  load collapsed the canvas to scale 0, with nothing to correct it
  afterward since nothing re-triggers a resize on a plain page load.
  Reverted to `window.innerWidth/innerHeight`, kept the (unrelated, safe)
  retry-burst behavior on rotation, and added a guard against ever
  committing an invalid scale again.
- **Fix: menu swipe up/down on touch was unreliable, and swiping down could
  change the currently selected setting instead of moving off it.** The
  gesture classifier suppressed *every* swipe direction whenever the touch
  released on a stepped row (Game speed, Victories limit, ...), but the
  underlying collision this guarded against is purely horizontal — a
  stepped row's own tap only reads which half was touched, never how far
  up or down the finger moved. A stepped row's tap band is a full row
  tall, far more travel than the vertical swipe threshold needs, so an
  intentional swipe landing on one (common on any settings screen mixing
  stepped and toggle rows) was read as a stationary tap instead — and a
  second tap on the already-selected row activates it, which is what
  changed the value instead of navigating away. Vertical swipes are no
  longer suppressed by this guard; only the horizontal "swipe back"
  gesture still is, which is the one that actually collides.

## v2.4.47

- **Fix: Android tablets could not rotate to landscape** — a single APK
  serves phones, tablets, and TV boxes, and the check used to tell a TV
  apart from a handheld (`DeviceHasTouchscreen()`) can't also tell a tablet
  apart from a phone, since both report a touchscreen. Every tablet fell
  into the phone branch and got hard-locked to portrait. A tablet is now
  detected directly (`smallestScreenWidthDp >= 600`, Android's own
  phone/tablet threshold) and given the same landscape treatment as a TV
  box. Not verified on a physical tablet — none available in this
  environment.
- **Fix: rotating to landscape on iPhone (itch.io/WASM) could leave the
  game canvas wrong-sized** — cropped or mis-scaled after rotation, while
  simulating the same rotation in a desktop browser never reproduced
  anything wrong. iOS Safari can report stale `window.innerWidth/
  innerHeight` (and even `visualViewport`) for a few frames while its own
  layout and toolbar-chrome animation settle after a rotation; the CSS
  canvas-fit logic only recomputed once per `resize` event, so a run that
  landed mid-settle locked in a wrong scale with no later event to correct
  it. It now prefers `visualViewport` dimensions and recomputes repeatedly
  for a short window after `resize`/`orientationchange` instead of trusting
  the first pass. Not verified against real iPhone hardware — the
  underlying race is a real-device timing quirk that a desktop browser's
  atomic resize can't reproduce, so this could only be checked for
  regressions on the normal (non-rotating) path.

## v2.4.46

- **Fix: Game speed (and every other stepped row) still could not be
  lowered via touch after v2.4.45** — the actual root cause, found by
  driving the deployed build with a plain mouse click (which bypasses both
  of the last two fixes' code paths entirely) and watching the value go
  the wrong way. A stepped row's `"<  value  >"` is drawn right-aligned
  near the row's right edge, but the tap target was one wide rect split
  down the row's own raw geometric middle — so on a row with a long label
  and a short value (Game speed's `"<  3.0  >"`), the visible `<` sat
  physically inside what a 50/50 split called the row's right half, and
  tapping it increased the value instead of decreasing it. `>` — further
  right, safely past either boundary — correctly increased either way,
  which is exactly why this read as "raising works, lowering doesn't"
  across two prior fix attempts. The tap target now splits at the drawn
  value block's own midpoint instead of the row's. Re-verified live: the
  exact click that increased the value on the deployed v2.4.45 build now
  decreases it.

## v2.4.45

- **Fix: Game speed (and every other stepped row) still could not be
  lowered via touch on the WASM/browser build**, reported live on itch.io
  after v2.4.44 shipped the native version of this fix. A browser fires
  both a real `FINGER_UP` and a synthesized `MOUSE_BUTTON_DOWN` for one
  physical tap; native SDL tags the synthesized one so it can be skipped,
  but Emscripten's tagging can't be trusted, so on WASM both ran —
  dispatching every menu tap and main-menu button press twice, from two
  independently computed coordinates, which is what let the two dispatches
  of one tap on a stepped row's left half disagree about which half it
  actually was. A short debounce, keyed off the same clock already used to
  dedupe a multi-finger `FINGER_UP` re-fire, now recognizes the WASM mouse
  event as that tap's own browser echo and drops it — `FINGER_UP` alone
  drives WASM menu touch, matching how the in-game aim code already picks
  one input path on that platform.

## v2.4.44

- **WASM/browser hosts can now add real network bots.** A browser tab can't
  open a raw TCP socket, so `netbot.cpp`'s WASM half was a permanent stub —
  a WASM host could add a "Bots" row but it would always fail. Replaced with
  a real transport: each bot is its own WebSocket connection to the same
  server the host is already using (fb-server already speaks WebSocket on
  its normal port), lobby lines as text frames and in-game payloads as
  binary frames. A leader now waits (up to 3s) for every bot's async
  WebSocket handshake to finish before broadcasting the level sync, closing
  a start-order gap the async connect uncovers. Verified against a real
  server + browser session: two bots played two full rounds, exchanged
  malus in every direction, correct per-round stats.
- **Bot AI scores landings on position and cluster shape, not just pops.**
  Previously any non-popping shot tied at the same score regardless of
  where it landed, so most non-popping play was effectively random, and any
  pop — however weak — always dominated by three orders of magnitude.
  Ported the scoring model (pop/detach/cluster weights, positional heatmap)
  from the zepr/fbjs clone's bot, scaled to integers: a deep pop can now
  lose to a strong cluster placed high up, and a non-popping shot has a
  real preference for its own color instead of a coin flip.
- **Fix: a stepped row (Game speed, Victories limit, bot count, ...)
  decreased via its left half, but tapping there was frequently read as a
  swipe-back gesture instead** — an ordinary tap can drift 40+ logical
  units while the finger is down, especially on a narrow phone, which is
  exactly the threshold the swipe-back heuristic used with no equivalent
  check on the right half. A stepped row's tap zone now gets first look at
  a touch landing on it before swipe gestures apply.

## v2.4.43

- **Redesigned every full-screen sub-menu around a shared `menulist::List`
  widget** (`src/menulist.h`/`.cpp`, new) — Local Multiplayer, Change Keys,
  the LAN/Net server lists, the joined-server lobby, and the game room all
  now share one scrolling row list, sidebar, header bar, and footer hint at
  a 20px type size instead of five independently hand-rolled layouts (a
  small wood popup covering under half the canvas at 15px type, plus the
  game room's own hardcoded row table). The list scrolls instead of forcing
  rows to be relocated or deleted for want of space, and every row is a tap
  target on top of the existing keyboard/gamepad navigation. The room
  screen's own per-player settings grid and roster sidebar keep their
  bespoke rendering — the shared widget wraps around them rather than
  replacing them.
- **World-map backdrop on every one of those screens**, not just the lobby
  and room that already had it — `menulist::DrawWorldMapBackdrop()` draws
  `share/gfx/back_netgame.png` full-canvas and masks its own baked-in
  watermark behind the footer hint, and every screen's panels now use a
  shared lower fill opacity (`kMapFillAlpha`) so the map actually shows
  through instead of reading as a sliver at the edges. An earlier attempt
  that lowered panel opacity without swapping the backdrop was tried and
  reverted after it made text hard to read against the busier main-menu
  artwork — the map first, then the lower opacity, is what makes it work.
- **`back_netgame.png` itself replaced** with a colorful political-boundary
  map (teal ocean, pastel per-country fills) — the previous texture, unedited
  since the project's original Perl-era "netgame first try" commit, was a
  flat monochrome red/tan/sepia image.
- Three real overlap bugs found and fixed while live-testing the above on a
  real Android device: a long server name or room-role label ran into its
  right-aligned value with no truncation (`menulist::List` now measures the
  value first and truncates the label to fit); a >5-cap room's Match Rules
  list overlapped the wider 2-column roster sidebar by 60px (the list now
  narrows to match); a long room title could overlap the header's "Start
  game!" button (the header bar now truncates the title the same way).
- Fixed the lobby's "Create Game Room" row losing tap-to-create along the
  way — an early version of the conversion made it a `splitAdjust` row for
  its "< 20 players >" display, which sends Left/Right on every tap and
  never Return, so touch players could resize the room but never actually
  create it. Restored non-`splitAdjust` behavior (tap = create) while
  keeping the same bracketed value text.
- Fixed the Local Multiplayer panel never highlighting its own selected row.
- `docs/store-assets/screenshot-1-follow-server.png` and
  `screenshot-2-game-room.png` (and their `docs/screenshots/` masters)
  recaptured against the new UI and map — the previous captures still
  showed the old wood-popup panels.
- **Windows, Linux, and the WASM browser build now use the same
  close-up-penguin-face icon macOS already had** (`tools/make-desktop-icons.py`,
  new) — `SDL_SetWindowIcon` was already loading that art natively on macOS
  (doubling as the Dock icon), so it was carried to the other three platforms
  that can use a 48x48 source without a blurry upscale: `frozen-bubble.ico`
  (Windows, compiled into the .exe), the Linux AppImage's hicolor icon, and
  a base64-inlined browser-tab favicon for the WASM build. iOS and Android
  are untouched — both need much larger masters (1024px, 512px) than this
  source could usefully upscale to, and already have dedicated sources.
- **Fix: a network room's Up/Down navigation could never reach "Start
  game!"** — `maxActions` in the room's key handler was a stale hand-count
  that predated the `Bots`/`Bot skill` rows, undercounting the true row
  total by up to two, so wraparound skipped the Start row entirely.
  Rederived from the same row-index enum the room's own renderer uses so
  the two can't drift apart again.
- **Fix: a hosted bot's malus attacks never reached the human player, and
  a human's attacks on a bot never reached the bot** — two independent bugs
  in the netcode added for in-room AI bots, both found live while
  reproducing a "no malus with bots" report and fixed together:
  - `OwnsSenderId()` (added to stop a bot's own fire/stick messages from
    being replayed onto its own board) also caught the bot's own `'g'`
    malus-attack messages, which are not a replay of the sender's board —
    they are a hit on a *different* one. `'g'` is now exempted from that
    suppression, and the receive handler now credits whichever board this
    client owns matches the destination nick, not just the local player's.
  - Separately, a bot's own connection never recognized *any* incoming game
    message as one: the check gating it assumed player ids were small
    integers, but the server actually assigns `'A'`-`'z'` (ordinary
    printable ASCII) — so the check never matched, silently leaving that
    queue empty for the bot's entire match, every match, since bots were
    added. Replaced with the same state-based gate `NetworkClient` already
    uses (`myPlayerId != 0`, i.e. past the game-start handshake) rather
    than sniffing the byte's value.
  - Both directions verified live against a local test server with a real
    hosted bot, not just by inspection.

## v2.4.42

- **Fix: Android build rejected by Play Console for not supporting 16 KB
  memory pages.** Two causes, both in `android/app/`. First, the pinned NDK
  (r25) doesn't 16 KB-align a shared library's LOAD segments by default --
  that only became automatic in NDK r28+ -- so every `.so` this build
  produces needed the linker flag explicitly (`CMakeLists.txt`). Second,
  `libc++_shared.so` is a prebuilt file NDK r25 copies into the APK
  verbatim; we never compile it, so no linker flag can reach it, and it
  stayed 4 KB-aligned regardless. Switched `ANDROID_STL` from `c++_shared`
  to `c++_static` (`build.gradle`) so libc++ is baked into each of our own
  (now-aligned) libraries instead of shipped as that separate prebuilt file
  at all. Safe here specifically because every boundary between this app's
  shared libraries is SDL3's plain C API, not C++ objects or exceptions
  crossing library edges. Verified on-device: clean launch, no
  `UnsatisfiedLinkError`, all three ABIs' `.so` files 16 KB-aligned.

## v2.4.41

- **fb-server can cap concurrent bots** (`-b`, default 20; `-b 0` refuses
  every bot). A bot identifies itself with a `BOT` command right after
  connecting -- it is otherwise an ordinary connection, indistinguishable
  from a person at the protocol level -- so this is opt-in and server-wide,
  not a limit on connections generally (that is already `-m`'s job). Unlike
  a person, a bot's shots run level generation, malus and chain-reaction
  logic on the operator's CPU on every one of them, which is the resource
  this flag is actually about. Past the cap a `BOT` command gets
  `BOT_LIMIT_REACHED`, the client shows the player why and drops that
  connection back to being a plain lobby client -- it can still join and
  play as a person, just not register as a bot. See
  [SetupServer.md](SetupServer.md#optional--limit-concurrent-bots).
- **Local multiplayer goes up to five players.** The cap was four, but the
  engine's own ceiling has always been five: `NewGame`'s case 5 is a
  hand-authored layout (one full board in the centre, four minis in the
  corners) that five-player network rooms already used, and the per-seat
  state -- `player1Keys`..`player5Keys`, `controllerInputs[5]`,
  `CTRL_SC_PLAYERS` -- was sized for five throughout. Only the local setup
  screen's own limit was lower. It now lives in one named constant rather
  than as literals spread across the menu, the clamps and the round-end
  check.

  One of those literals would have bitten: the round-completion state that
  lets you move on after a round only fired for local games of four or
  fewer, so a five-player round would have ended and then refused to
  continue. Also fixed the Team Mode label, which named a fixed
  "P1+P3 vs P2+P4" pairing regardless of the count -- it now derives from
  the same rule the teams themselves come from, so it reads
  "P1+P3+P5 vs P2+P4" at five and cannot promise a split the game does not
  play.

- **New: bots in local multiplayer.** The setup screen takes a bot count and a
  skill, and the bots fill the highest player slots so player 1 is always a
  person. They need no controller, so the "not enough controllers" warning
  only counts the human seats now. A bot aims by flying a probe bubble through
  the real launch physics -- the same movement, collision and cell-resolution
  code a fired bubble uses -- once per candidate angle, and keeps the angle
  whose landing clears the most, so it cannot drift out of step with the game
  the way a separate model of the board would. It then drives the same
  shooter controls a keyboard does rather than placing bubbles directly,
  which is what makes its launcher visibly swing onto the shot.
- **New: bots in network game rooms.** The host picks 0-4 bots and a skill
  under the room's player list, and each one joins as an ordinary member with
  its own connection to the server: everyone sees it in the roster, it counts
  against the room's cap, and it plays and takes attacks like anyone else.
  Only the host simulates them, using the same aiming as local play. Every
  board this client speaks for -- its own and its bots' -- now answers for
  itself in each part of the protocol that counts connections, including the
  end-of-round handshake, where one silent seat would have stalled the next
  round for the whole room.
- **New: `/kick p2` in the game room.** The host can remove a player by roster
  position or by nickname. The server has always supported this and enforces
  that only the room's creator may do it; no client had ever sent the command,
  and a player who was kicked was left looking at a room the server had
  already removed them from.
- **Bots plan one shot ahead, and react faster on Hard.** The bot already
  knows what colour is queued behind its current shot -- the same preview a
  person reads off the launcher -- and now credits a candidate shot for the
  combo that bubble could make next, on top of whatever it pops immediately.
  It cannot talk the bot into a worse shot for the sake of a setup: an
  immediate pop is still worth a thousand points a bubble, so the lookahead
  only ever breaks a near-tie between shots that do about the same right now.
  Hard weighs this most, Normal less, and Easy not at all. Reaction time is
  now skill-scaled too (previously the same short, semi-fixed pause for every
  bot): Hard commits to its shot in roughly a tenth of the time Easy does.
- **Fix: attack bubbles could hang in mid-air.** A malus bubble rises from the
  bottom of the board and parks one row under whatever it meets. Both halves of
  that journey scanned its column starting from row 0, which cannot tell "the
  column's lowest bubble is the ceiling row" from "the column is empty" — so a
  malus sent to a column the round had already cleared parked at row 1 with
  nothing above it. Unattached bubbles are only swept up after a pop, and a
  malus landing alone pops nothing, so it simply hung there until the player
  happened to clear something else. An empty column now sends it to the ceiling
  row, which is attached by definition. Most visible on the small side boards
  of a 3+ player game, which take attacks from every opponent at once.
- **Fix: chain-reaction bubbles on the small side boards swung far outside
  them.** A chain bubble falls until it passes a screen Y threshold, then arcs
  back up to its target. The original picks that threshold per board
  (`bin/frozen-bubble` line 2525) — 185 for the two top side boards, 415 for
  the two bottom ones, 380 for the centre — but the port used 380 for every
  board. A top side board's chain bubble therefore sank to y=424, roughly two
  hundred pixels below its own board and straight through the centre board,
  before turning around, hanging visibly at the top of the swing back.
- **Fix: blocking a player did not survive a restart.** `/block` and
  `/unblock` saved through the path that never rewrites the block list to
  disk, so the block worked for the rest of the session and was then silently
  forgotten — putting an abusive player's chat back in front of someone who
  had deliberately shut it out. Blocks now persist. The existing test called
  the save routine directly and so passed throughout.
- **Fix: `/block Alice ` (trailing space) silently blocked nobody.** The nick
  was trimmed at the front but not the back, so it never matched the nick the
  server reports on incoming chat, while the UI still confirmed the block.
- **Fix: report text is no longer able to inject protocol lines or log
  entries.** A newline pasted into `/report`'s reason split the message into
  two commands, the second of which the server would execute. The client now
  rejects control characters, and the server folds them out of `reports.log`
  independently — a hand-rolled client can no longer forge log entries that
  frame another player.
- **Fix: a paid subscription could be ignored for a whole session** (Android).
  Ad removal is derived from two independent Play queries, and either one
  coming back with a transient error stopped the *other* one's result from
  being applied at all — so a Play hiccup on the one-time-purchase lookup left
  an active, paid yearly subscriber looking at ads until the next launch. The
  entitlement is now granted on any evidence of ownership, and revoked only
  when both queries actually answered.
- **Fix: the Mobile Ads SDK was never initialized** (Android). The manifest
  disables AdMob's own auto-init (it collides with SDL's EGL surface at
  startup), and the code that was meant to take over never ran, so ad requests
  went out against an uninitialized SDK and worked only by its internal
  fallback — leaving the first request, the one the test-device allow-list
  exists to protect, outside any guarantee. Init now happens lazily on the
  first ad load, verified on-device.
- **Fix: an introductory offer would have displayed the wrong price**
  (Android). The Settings row showed the subscription's first pricing phase,
  which is the free trial or discounted period whenever one is configured in
  Play Console — printing "$0.00" beside a plan that renews at full price. It
  now shows the recurring price.
- **Fix: a network game counted you twice, and then would not start round 2.**
  The server truncates nicknames to 10 characters; the client kept the full
  one. When the server sent back its authoritative room roster after the
  start, the client compared it against its own list *by nickname* — and
  `"android_user"` didn't match the `"android_us"` the server echoed, so it
  added the local player a second time as a phantom. That inflated the player
  count (a 5-player game reported 6), drew a duplicate board, wrongly switched
  on the >5-player battle-royale HUD, and deadlocked the end-of-round
  handshake, which waited for a ready signal the phantom could never send —
  so winning a round left you unable to start the next one. Only triggered
  with a nickname longer than 10 characters, which is why short-nicked players
  never saw it. The client now clamps to the same limit the server enforces.
- **Fix: blocking a player was bypassable by changing one letter's case.**
  The block matched nicks exactly, but the server's own nick-uniqueness check
  is case-sensitive too — so `Alice` and `alice` can be connected at the same
  time as two different people, and anyone you blocked could reappear just by
  reconnecting with the case flipped, while your UI still said they were
  blocked. Matching is now case-insensitive. Nicks are also clamped to the
  10-character limit the server enforces, since a longer stored nick could
  never match what the server actually reports.
- **Fix: Android builds reported their version as `v0.0.0-nocmake`.** Android
  compiles through `android/app/CMakeLists.txt`, not the root one, so the
  `APP_VERSION` the root file defines for every other platform never reached
  it — every APK ever shipped showed the placeholder in the Settings panel.
  It now comes from `build.gradle`'s `versionName`, which the release
  checklist already bumps.
- **Fix: team-assignment control traffic could show up as chat.** The lobby's
  fallback text view didn't hide `!team:` protocol messages the way the chat
  dock did, so the same message list rendered differently depending on which
  screen was up. Both views now share one filter.

## v2.4.40

- **New: two ways to remove ads** (Android) — a $5/year auto-renewing
  subscription (`remove_ads_year`) or a $15 permanent unlock
  (`remove_ads_forever`). Both live as rows in the Settings panel, showing
  Play's own localized price; the yearly row states that it renews and where
  to cancel, before you buy.
- **Fix: ad removal could never actually be purchased.** The only way to
  trigger it was pressing `R` on the chain-reaction prompt — and nothing maps
  a touch or a controller button to `R`, so no phone, tablet, or TV box could
  reach it. (A code comment claimed it was "mapped from a controller button";
  no such mapping existed.) It is now a normal Settings row, reachable by tap,
  keyboard, and controller alike.
- **Fix: the Settings panel drew outside its own background.** The content had
  outgrown the fixed 280px box, so "Reset all settings" and the two help lines
  rendered over the title screen behind it. The panel now measures its rows
  and sizes itself, so it stays correct as rows come and go by platform and
  entitlement.
- **New: block and report abusive players.** `/block <nick>` in chat hides
  someone's messages — in the lobby and mid-match both — and takes effect
  immediately without needing anything from the server, so it works even on
  a server with no moderation at all. `/unblock <nick>` undoes it, `/blocked`
  lists them, and the list is saved per device (up to 32). A blocked player's
  in-game messages are dropped on arrival rather than hidden at draw time, so
  they don't play the chat sound either — an audible ping for a message you
  can't see would be worse than not blocking.

  `/report <nick> <reason>` sends a report to that server's operator, who
  reads it from `reports.log`. Deliberately never acted on automatically:
  nicks are chosen fresh every connect and aren't tied to any account, so
  auto-kicking on report would hand every player a way to remove anyone they
  liked. The client says the report was "sent to the server operator" rather
  than implying anything happens on its own.

  This also closes an App Store blocker — Apple's Guideline 1.2 requires
  apps with user-to-user messaging to offer blocking and reporting.
- **Fix: the server wrote `reports.log` (and would have written any relative
  path) into the filesystem root.** fb-server daemonizes with `cwd=/`, so a
  bare `fopen("reports.log", "a")` fails on any real install — reports would
  have been silently dropped while the reporter was told they'd been filed.
  Resolved to an absolute path with the same precedence as `notify.dat`
  (`FB_SERVER_REPORT_FILE`, then `$HOME/.fb-server/`, then
  `/var/lib/fb-server/`), and a write failure now returns `REPORT_FAILED` to
  the client instead of a false `OK`.

## v2.4.39

- **New: follow a server from its lobby, not just the server list**, with an
  indicator when the server doesn't support it. The header of the online
  lobby now carries the same follow toggle the LAN/Net list rows have (press
  **F**, or tap it), so it's reachable no matter how you got connected —
  picked off a list, found via LAN discovery, or typed in by hand. The client
  probes the server once per connection with a side-effect-free `NOTIFYUNREG`
  and reads back whether it was understood, so an older `fb-server` (or
  anything else answering on that port) shows "not supported" instead of the
  toggle silently doing nothing.
- **Fix: iOS builds were missing `NSLocalNetworkUsageDescription`.** Without
  it, iOS 14+ silently refuses any local-network connection attempt — LAN
  play included — with no error the app can catch. Added to
  `cmake/iOSInfo.plist.in`.
- **Fix: `notify-relay`'s APNs sender could never have delivered a real
  push.** It passed the `.p8` key's file *path* to `aioapns`, which expects
  the key's PEM *contents* — every send failed parsing the pathname as PEM
  before reaching Apple. Invisible until real credentials were supplied,
  since stub mode never constructs the sender at all. iOS push confirmed
  against live APNs on a real device once fixed — see
  [docs/PUSH_SETUP.md](docs/PUSH_SETUP.md).
- **Fix: the generated iOS entitlements file (`FrozenBubble.entitlements`)
  could never be signed with.** Its own doc comment contained a literal `--`
  sequence, which Apple's plist parser (AMFI) rejects inside an XML comment,
  so `codesign --entitlements` failed outright on every attempt. Also
  documented the real gotcha it was trying to explain: signing with only that
  file's `aps-environment` key (rather than the full entitlement set a
  provisioning profile carries) fails install with "missing
  application-identifier entitlement" — [docs/IOS.md](docs/IOS.md) now shows
  pulling the full set out of the profile itself.

## v2.4.38

- **Fix: Android TV launched in a squeezed portrait window instead of filling
  the screen.** A per-device orientation change shipped in v2.4.37 picked
  portrait or landscape based on whether the device had a touchscreen — but
  Android TV boxes register a touch device too (both because Android TV
  itself can claim the touchscreen feature, and because SDL registers a touch
  device for any virtual input device, which every Android device has), so
  every TV got portrait. The game now asks the device's UI mode instead.
- **Fix: lobby and game-room chat did nothing on Android TV**, a side effect
  of the same touchscreen check above gating the keyboard handover chat
  needs. TV boxes have no keyboard either, so they need that handover just
  as much as a phone; the check is gone. Verified on real Fire TV hardware.
- **Docs:** noted that a sluggish Fire TV is usually fixed by a reboot —
  under [Android TV](README.md#android-tv) in the README.

## v2.4.37

- **New: follow a server and be told when someone joins it.** Press **F** on a
  server in the LAN or Net list, or tap the star at the left of its row, and
  that server will notify your phone when a player joins — so a quiet server
  can tell you a game is starting instead of you checking it. Followed servers
  are saved per device, up to eight.

  The notification is delivered by the OS, so it arrives with the app
  backgrounded or fully closed; it is deliberately suppressed while the app is
  in the foreground, where the lobby already shows who is online. Rate-limited
  to one per device per 10 minutes so a busy server can't turn into a stream of
  banners.

  Server-side this is a new `NOTIFYREG`/`NOTIFYUNREG` protocol pair and a
  registration table (`server/notify.c`) that is deliberately *not* tied to a
  connection: everything else in the server is keyed by file descriptor and
  freed the moment a socket closes, which is exactly the wrong lifetime for
  something whose whole purpose is to reach a device that has disconnected.

  Actual APNs/FCM delivery is handled by a new optional sidecar,
  `server/notify-relay/`, rather than by `fb-server` itself — the game server
  has no TLS stack and runs one blocking event loop for every connected player,
  so an HTTP/2 handshake with Apple mid-round would stall the game. It fires a
  best-effort UDP datagram instead and moves on; if the relay is down, missing,
  or misconfigured, the datagram is dropped and gameplay is untouched. Operators
  who don't want the feature can simply not run it. See
  [SetupServer.md](SetupServer.md).

  Device-token acquisition is implemented on both platforms: `src/push_ios.mm`
  requests permission and registers with APNs (grafting its callbacks onto
  SDL's application delegate rather than replacing it, which would stop the app
  launching), and `PushManager.java` obtains an FCM token. Foreground
  suppression is handled per platform — a `UNUserNotificationCenterDelegate` on
  iOS, and on Android by FCM's own behaviour, which routes a notification
  payload to the app instead of the tray while it is in front.

  **Firebase is optional and off by default.** The Gradle plugin is applied only
  when `android/app/google-services.json` is present, and `PushManager` reaches
  the SDK by reflection, so a clone without credentials — including CI — builds
  and runs exactly as before. Both paths are verified.

  **Still needs credentials to deliver anything.** iOS additionally needs a
  signed build: APNs will not issue a token without the `aps-environment`
  entitlement, which free sideloading profiles do not grant. The build now emits
  `FrozenBubble.entitlements` to sign with. See
  [docs/PUSH_SETUP.md](docs/PUSH_SETUP.md) for both consoles end to end.

  **Android verified end to end on real hardware**, including two bugs only a
  real device and real credentials could surface: `androidPushToken()` looked
  up `PushManager` with `FindClass()` by name, which silently returns null
  when called from a thread the JVM didn't create — the SDL game thread is
  exactly that — so no real device ever obtained a token. Fixed by routing
  through a one-line static wrapper on `FrozenBubbleActivity` instead, reached
  via the already-valid Activity object rather than a name lookup, mirroring
  `androidFetchUrl()`. Separately, `notify-relay`'s pinned `apns2` dependency
  turned out to hard-require `PyJWT<2.0` while `firebase-admin` requires
  `PyJWT>=2.5.0` — no version of either satisfies both, so the relay image
  could never have built with real credentials at all, blocking Android
  delivery too. Replaced with `aioapns`, moving the relay's receive loop onto
  `asyncio` in the process (a persistent APNs connection instead of
  reconnecting per push, and FCM's blocking call now runs via
  `asyncio.to_thread`). iOS delivery remains unverified against a real device
  pending Apple Developer Program enrollment.

## v2.4.36

- **Touch taps and swipes now land in the right place off a 4:3 screen.** They
  were mapped onto the 640×480 playfield by scaling the raw touch position,
  which is only correct on a window shaped exactly like the canvas — true of
  every desktop window and no phone or Android TV panel. On a landscape phone
  this compressed the horizontal axis to 61% of true, and made swipe-left-to-
  go-back need a swipe 1.6x longer than intended; portrait was worse still.
  Fixed by mapping through the same letterbox-aware conversion the mouse
  already used. Affects iOS, Android TV, and any non-4:3 desktop window.
- **iOS now rotates freely** instead of being locked to landscape, matching the
  browser build (which cannot lock orientation at all). Portrait renders the
  playfield as a band across the screen rather than filling it.
- **Android now opens in the right orientation for the device**: portrait on
  phones and tablets, landscape on TV boxes, decided automatically from
  whether the device has a touchscreen — the same one APK serves both.
- **New: swipe left to leave a round in progress**, for touch devices that have
  no Escape key, gamepad B, or Android back button — iOS in particular had no
  way to leave a game at all. Confined to the bottom of the screen, level with
  the launcher or below, so it can't be triggered by mistake while aiming.
- **The game speed setting can now be changed by tapping**, not just from a
  keyboard. It's stepped with Left/Right rather than activated, so the old
  tap-to-activate gesture silently did nothing for it; a second tap on either
  half of the row now steps the value down or up.
- **Lobby and game-room chat can now be typed into by tapping.** Activating the
  chat row used to go straight to "send", which did nothing with an empty
  field and looked broken. It now raises the on-screen keyboard properly.
- **Composing a chat message no longer hides the conversation.** The whole room
  used to be replaced by a bare input box; it now grows the chat log to show
  as many recent messages as fit, with the room's map still behind it.
- **The on-screen keyboard no longer covers the field you're typing into**, on
  iOS and Android. The rect telling the OS where to shift the view for was
  being passed in canvas coordinates instead of window coordinates, so the
  shift was wrong on anything but a 4:3 screen.
- **The letterbox bars around the playfield are reliably black**, rather than
  taking on the last UI colour that happened to be drawn — most visible in
  portrait, where the bars are a third of the screen.
- **Removed the "Continue when players leave" room setting** — it's now always
  on, matching the only value most hosts used it at. Everything else in the
  game room shifted up one row's worth of internal bookkeeping only; no other
  behavior changes.
- Fixed an Android build issue where compiling the game corrupted a shared
  header in the SDL_image submodule tree, breaking the next iOS build until it
  was manually restored.

## v2.4.35

- **New: an experimental iOS build**, produced by `tools/build-ios.sh`. It is
  **unsigned**, so it has to be re-signed before a device will install it, and
  nothing is published on the releases page — to play on an iPhone today, use
  the browser build. SDL3 and its satellites are compiled from source for the
  platform, assets resolve from inside the app bundle, saves and logs go to the
  app container, and HTTP goes through NSURLSession since iOS ships no `curl`.
  Hosting a LAN game is unavailable there, as on Android and Windows. See
  [docs/IOS.md](docs/IOS.md), including what is still unverified.
- **Mouse and touch aiming now default to on where there is no keyboard** — in
  the browser, on iOS, and on Android phones and tablets — and stay off on
  desktop and Android TV. A single Android APK serves both TV boxes and phones,
  so the default is decided at runtime from whether the device has a
  touchscreen. A stored preference still wins, and keyboard and controller
  aiming keep working alongside it.
- **New: "Reset all settings"**, at the bottom of Settings → Keys. It restores
  key bindings, speed, sound and mouse aim, and asks for a second press before
  doing anything.
- **List-style panels are now tap-to-select on touch devices** — settings, the
  LAN and Net server lists, the connect form, and the online lobby and game
  room. The first tap on a row highlights it and a second tap activates it, so
  a row can be read before it changes. In the game room's per-player grid a tap
  picks the cell first, so a mis-tap no longer changes the wrong player's
  setting.
- **3-player rounds no longer keep the death-enlarged launcher** — every other
  player count put it back, and the offset also drifted a pixel per death
  instead of applying once.
- **Clearing a single-player level no longer scores twice** — a chain bubble
  still in flight when the win panel appeared could re-enter the scoring branch,
  awarding a second 1000 and writing a duplicate row into the high scores and
  the level history.
- **The training-mode clock no longer counts paused time**, matching the
  high-score timer beside it.
- **Replugging a controller now works** — each hotplug leaked a gamepad and
  consumed a slot permanently, eventually walking a pad into a slot past the
  bindings where its buttons silently stopped responding.
- **Muting no longer restarts the music** — muting stopped playback outright, so
  unmuting had to name a track and always resumed the in-game theme regardless
  of what had been playing. It now pauses and resumes.

## v2.4.34

- **Android upgrades no longer strand a half-extracted asset tree** — installing
  a new version now rebuilds the managed asset directory completely, and an
  extraction interrupted by a crash, a kill, or a full disk is detected and
  redone on the next launch instead of leaving the game running against a
  partial tree. Settings and high scores are never touched by this.
- **Browser saves now survive a reload** — settings, key bindings, level
  history, and high scores are stored in IndexedDB rather than in memory, so
  they persist across a page reload in the same browser and origin. See the
  scope note in [web/README.md](web/README.md#saved-data).
- **Settings and high scores are written the moment they change**, rather than
  only at a clean shutdown, so a crash or a closed tab no longer discards the
  session's progress.
- **Saves can no longer be lost to an interrupted write** — each file is written
  out in full and swapped into place, so a crash mid-save leaves the previous
  high-score table intact instead of a truncated one.
- **The high-score screen no longer shows blank level thumbnails** — saving
  invented an empty level for every unused id, and each one it invented made it
  invent another, so finishing a single level wrote eighteen empty grids into
  the level history.
- **Fixed a ~1 MB leak at shutdown** — the high-score manager and settings
  objects ran their cleanup but were never freed, along with the surfaces and
  textures they owned.

## v2.4.33

- **Classic, Clear, and Team matches now use the correct win conditions** — an
  empty board no longer ends Classic or Team play by itself, while Clear Mode
  reliably awards exactly one win to the player who cleared their board.
- **Simultaneous final losses now resolve as a draw** without briefly or
  permanently crediting either player with a win or showing player one's
  winner panel.
- **Player departures now honor the room's continuation, surviving-team, and
  victories-limit rules**, including when a departure makes an in-progress
  next-round wait terminal.
- **Local 2–4 player setup now exposes a reachable victories-limit setting**
  and carries the selected value into the match. Finite matches return to the
  menu when the limit is reached, while unfinished 3- and 4-player matches can
  advance after every player's round-end animation completes.
- **Chain reactions now choose valid targets on flipped boards**, reserving the
  complete connected group and cancelling invalid cross-chains.
- **High-speed shots no longer tunnel through occupied bubbles** on full-size
  or mini boards, and now attach at their first collision.
- **Levelset high scores no longer go blank** — a new high score, or just the table reflowing to fit one in, could silently wipe the name/level/time text of any entry copied in the process. Text now travels with the entry instead of being dropped.
- **Multiplayer targeting indicator now actually renders** — it never received a font, so it silently failed to draw every time.
- **Server list no longer shows dead servers as online** — a closed port could still read as a successful connection; latency checks now confirm the connection actually succeeded.
- **Fixed several settings/diagnostic messages being silently discarded** — a logging category mistake meant warnings about e.g. an unwritable settings file never appeared anywhere.
- **Hardened against corrupt or malicious input**: out-of-range window height, NaN/infinite speed multiplier, out-of-range saved key bindings, and a server-side integer overflow are all now rejected or clamped instead of propagating.
- **Fixed a gamepad button-to-player mapping bug** — the button stride was smaller than SDL3's button count, so some buttons could control the wrong player's ship. Note: this changes the stored binding layout for players 2–5, who will need to rebind their controllers once.
- **Hosting a LAN server no longer kills unrelated `fb-server` processes** on a busy port — it now reports the conflict and lets you find the real owner.
- **Client no longer crashes if a menu image asset is missing** — failures are now logged with the missing path instead of crashing the moment the panel opens.
- **Fixed a memory leak during menu background animations** and a second leak in level-editor-era candy image handling.
- **Server-side memory and correctness fixes**: an empty room name could consume a game slot invisibly and unjoinably; closing a room could leak a small allocation per remaining player; the lobby's free-player count could disagree with its own player list.
- **CI now runs the test suite under AddressSanitizer/UndefinedBehaviorSanitizer on Linux**, closing a gap where memory-safety fixes were unverifiable on macOS.
- Numerous internal hardening and cleanup changes: WebSocket handshake edge cases, a crash in the plasma menu transition when its asset is missing, dead menu code removed, and singleton lifetime/initialization cleanups.

## v2.4.32

- **Fixes the browser build, which failed to link in v2.4.31** — a diagnostic added in v2.4.31 was defined only for desktop builds, so the WebAssembly build did not link and that release went out incomplete. v2.4.31's changes are listed below and are all included here.

## v2.4.31

- **macOS download is now labelled by architecture** — the macOS build is Apple Silicon only, but shipped as `frozen-bubble-macos.dmg` with nothing saying so, and Intel Macs downloaded an app that could not launch. It is now `frozen-bubble-macos-arm64.dmg`, and the build fails rather than publishing if the binary is not the architecture the name claims. Intel Macs can build from source or play in the browser.
- **The version shown in-game is correct again** — the settings screen read v2.4.26 regardless of which release you were running. The version now comes from one place and matches the build on every platform, including the server's startup log.
- **Windows installer can no longer ship missing libraries** — the packaging step copied a fixed list of DLLs and ignored every failure, so a missing one still produced a working-looking installer that failed on the player's machine. The required libraries are now determined from the program itself, and the build fails if any is missing.
- **Server survives a busy discovery port** — if anything else was using the LAN discovery port, the server refused to start at all. It now starts, serves games normally, and explains that only broadcast discovery is unavailable.
- **A real HTTPS certificate is no longer destroyed by the setup script** — the server setup script only recognised older RSA certificates, so a current Let's Encrypt certificate was treated as invalid and overwritten with a self-signed one that browsers reject. It now recognises both, and refuses to overwrite existing certificates outright. Renewal instructions corrected.
- **Deployment credentials hardened** — the release workflow ran a third-party action from a moving branch while giving it the itch.io publishing credential. It is now pinned to a fixed, reviewed version.
- **Installed macOS builds find their assets** — a build installed outside an app bundle looked for game files in the directory it was compiled in, and failed anywhere else.
- **Android build docs match the actual build** — setup instructions described downloading SDL2 libraries by hand; the project builds SDL3 from submodules.
- **Removed dead SDL2-era files** — 97 broken links and three stale build/documentation files describing a build that no longer exists.

## v2.4.30

- **Desktop frame pacing fixed** — the frame limiter was measuring the wrong interval, so instead of holding a steady 60 fps it alternated a full-length pause with almost none, delivering frames in short/long pairs at roughly 107 fps. On a 60 Hz display about half of those were drawn and never shown, and the rest arrived out of step with the refresh, which read as stutter. Frames now arrive evenly.
- **Desktop now runs at exactly browser speed** — a side effect of the pacing bug was that the very short frames hit an internal lower limit, quietly adding about 6% to the game speed on desktop that the browser build never had. Desktop and browser now run identically at the same speed setting.
- **Display sync enabled on desktop** — the game now presents in step with the monitor instead of on its own clock, which removes a dropped or doubled frame every few seconds. Falls back to the frame limiter where the display driver does not support it.
- **Performance overlay** — press **F3** to show frames per second, frame-time range, and effective game speed against the configured speed, in the bottom-right corner. Off by default, remembered between sessions. Useful for comparing desktop against the browser build, and for telling a frame-rate problem apart from a game-speed one — they look the same while playing but have different causes.

## v2.4.29

Completes the high-severity fixes from the repository audit that v2.4.28 started.

- **Players can no longer impersonate each other** — the server relayed each in-game message with the sender byte exactly as the sending client wrote it, so a client could claim to be any other player in its room, or the room leader. The server now stamps every relayed message with the seat it assigned that connection.
- **A stray message no longer takes the server down** — a connection left in a room that had closed or kicked it could, with its next in-game message, terminate the whole server process and every unrelated game running on it. Only that connection is closed now.
- **Server privilege drop fails loudly** — when started with `-u`, a failed switch to the requested user was ignored and the daemon carried on with its original privileges. It now refuses to start, and also drops supplementary groups, which it previously kept.
- **Server rejects an implausible response length** — a hostile or broken master-server reply could steer the server's own buffer arithmetic; the value is now range-checked before use.
- **The game starts even when its settings file cannot be written** — an unwritable preferences folder previously left the game retrying forever before any window appeared, so it looked frozen. It now starts with default settings and says so.
- **A corrupt highscore or level file no longer prevents startup** — the bad entry is skipped and the rest of the file is kept, instead of the game closing during startup.
- **Long lobby listings no longer break the connection** — on a busy server, a single large message could permanently wedge the client's receive buffer: the lobby stopped updating and, in a game, moves from other players were silently discarded while boards drifted apart. No error was shown.
- **Windows: the game no longer stalls waiting for the network** — the client's per-frame receive was blocking on Windows, so the game could hang until the server sent something. *(Fixed by construction; not yet validated on Windows hardware.)*
- **Stale attacks no longer carry into a new game** — starting a different match kept attacks and counters from the previous one, which could land on a board belonging to a player who is no longer in the game.
- **WebSocket messages are sent whole** — a partially-sent message was reported as fully sent, which left browser clients misreading everything that followed on that connection.

## v2.4.28

- **Server crash on simultaneous disconnects fixed** — when several players in the same room dropped at once, the server could keep using a game it had already torn down. On the shipping build this corrupted whichever branch it read next and could write a bogus win to the stats file; under a sanitizer it aborted the process, taking every other room on the server down with it.
- **Server hardened against malformed LAN discovery packets** — a full-length discovery datagram could make the server read past the end of its receive buffer. Well-formed probes are unaffected.
- **Client hardened against malformed data from other players** — out-of-range bubble placements from a peer are now dropped instead of writing outside the board, team numbers are clamped to the valid range instead of indexing off the end of the team color table, and a non-numeric or oversized value in a room-options message no longer terminates the game.
- **Regression tests added** — the server use-after-free, the discovery over-read, and the team-number clamp each have a test that fails without its fix. The two server tests require a sanitizer build and report themselves as skipped otherwise, rather than passing without running.
- **Android releases are now upgradable** — CI previously generated a throwaway signing key on every run, so each release was signed by a different identity and Android refused to install it over the previous version. Releases are now signed with a persistent key held in repository secrets, and a tagged release fails rather than publishing an APK that cannot be upgraded. `versionCode` also advances per release instead of staying pinned. See `docs/ANDROID_SIGNING.md`.

## v2.4.27

- **Desktop game speed default raised to 3×** — new macOS, Linux, and Windows settings now match the browser default; existing saved speed preferences remain unchanged.
- **Round-stats team colors fixed** — winning players in Team Mode now retain their configured team color instead of switching to the generic green winner highlight.
- **All release builds restored** — Linux AppImage, macOS DMG, Windows installer, Android APK, and WebAssembly packages are built, attached to tagged GitHub releases, and deployed to their Itch.io channels.

## v2.4.26

- **20-player battle royale** — rooms can now hold up to 20 players (choose 5, 10, or 20 when creating a room), with new UI to handle the larger player count: an auto-ranked opponent view (the 4 visible mini-boards are kept on whoever's most relevant — targeting you, attacking, in danger, then anyone alive — with manual Tab paging as an override), a slot-relative target picker (keys 1–4 target whoever's shown in that view slot once more than 5 players are alive), a blinking attack-flash border on any board that's actually been hit, kill tracking (a new **KO** column in the round-stats table), a spectate mode for eliminated players (the same 1–4/0 keys pin an opponent's board into view instead of picking a malus target), and a compact 2-column player roster with a lobby room-list `(count/cap)` display for rooms above 5 players.
- **Team Mode** — new game mode for local multiplayer and network game rooms. Players are assigned to teams; malus attacks only go to players on other teams; the round ends when only one team remains alive. Rooms of 5 or fewer players assign teams via a per-player grid row; rooms above 5 players use a dedicated roster instead — press **A** in the game room to open it, with auto-balanced teams as the default and per-player overrides on top.
- **Clear Mode** — new game mode available in local multiplayer and network game rooms. First player to clear their entire board wins the round (last survivor also wins). Defaults to row compression off and malus disabled; both can still be toggled independently by the host.
- **Malus disable setting** — host can now disable malus attacks independently in both local multiplayer and network game rooms.
- **Online lobby and game-room refresh** — adds a persistent chat dock, larger scrollable room cards, an online-player sidebar, and grouped match settings.
- **Fix: classic single-player campaign inheriting a stale chain-reaction flag** — "Play All Levels" and "Pick Start Level" could silently inherit chain reaction being left on from an earlier Random Levels/2P/network session, even though the classic campaign is supposed to always run with it off.

## v2.4.25

- **Dead player's board now freezes mid-round** — in 3–5 player games, when a player is eliminated but the round continues, their board now ices over (and shows the frozen cap) so the elimination is clearly indicated, matching the original Frozen Bubble's `update_lost` behavior.
- **Fix: keyboard aim stuck after using the mouse** — once you aimed with the mouse, the latched mouse angle overrode the launcher every frame, so keyboard/controller aim stopped working until reload (most visible on the itch.io / WASM build). Keyboard/controller aim now reclaims control (mouse re-activates on the next mouse move).

## v2.4.24

- **Post-round stats screen** — after each multiplayer round, a per-player table shows bubbles **Fired**, **Popped**, malus sent (**Atk**) and malus received (**Def**); the round winner's row is highlighted. In network games, each client broadcasts its own round stats via the new `S` GAMEMSG opcode so every player sees exact numbers for everyone (not just themselves).
- **Lobby match summary** — when a network match ends and players return to the lobby, the host posts a summary to the chatroom: rounds played, plus each player's win count and match totals (fired / popped / atk / def).
- **Incoming-malus indicator** — when malus lands on your board, a fading toast above your launcher shows **who sent it and how many** (e.g. `dchau2  +12`). Repeated hits from the same attacker aggregate into one toast.
- **Fullscreen toggle in Settings** — Settings → Keys menu now has a Fullscreen ON/OFF row (desktop only; hidden on WASM). Persists across restarts.
- **Fix: native build broken since the malus-split fix** — `SendMalusToOpponent` referenced `currentSettings.teamMode`, a field that does not exist in this branch's `SetupSettings`, so the native target did not compile. Removed the stray reference.

## v2.4.16

- **Nickname saved** — last used nickname is remembered across restarts on desktop, Android, and web (browser uses localStorage)
- **Lobby player list** — in-lobby screen now shows names of available players (up to 9, with "+N more" for overflow)
- **Nick save fixes** — Set Name field clears before typing; nick saves immediately on confirm, not just on connect

## v2.4.15

- **Sound toggle in Settings** — Settings → Keys menu now has a Sound ON/OFF toggle; disables all music and SFX immediately and persists across restarts

## v2.4.14

- **Xbox controller: continue round fixed** — pressing A on an Xbox controller after a round ends now correctly continues to the next round in local multiplayer

## v2.4.13

- **Single player targeting fixed** — when the "Single player targeting" lobby setting is on, malus now automatically focuses on one opponent instead of splitting; manual keys 1–4 still override the auto-selection
- **Ghost player fix** — reconnecting with the same nickname no longer shows duplicate entries in the server lobby (stale connection is evicted immediately)
- **Android default nickname** — default nickname on Android TV is now `android_user` instead of `unnamed`

## v2.4.12

- **Game Speed setting** — adjustable in Settings → Keys; use LEFT/RIGHT on the "Game Speed" row to set 1.0–5.0×; saved per device to settings.ini
- **Fire TV fixes** — A button now continues to next round after game ends; minimize/resume no longer causes persistent slow speed
- **Malus bubble speed** — increased 25% and now frame-rate-independent

## v2.4.11

- See v2.4.12 (combined release)

## v2.4.10

- **Speed tuned** — native clients (macOS, Linux, Windows, Android TV) run at 1.25× base speed; browser (WebAssembly) runs at 3.0× normalized across all frame rates

## v2.4.9

- **Frame-rate-independent speed** — bubble and launcher movement now scale with delta time on all platforms; browser builds (WebAssembly) run normalized across all frame rates; native builds (macOS, Linux, Windows, Android TV) run at 1.5× speed

## v2.4.8

- **WebAssembly: swap creators fixed** — after a game ends, the server now correctly moves the player's connection back to normal lobby mode (previously left in in-game priority mode), preventing the 5-second in-game timeout and stale duplicate entries when starting a new game with swapped roles
- **WebAssembly: round 2+ sync fixed** — browser client waits for all level-sync messages to arrive before starting each subsequent round (same mechanism as the round 1 fix in v2.4.7); prevents the ~30-second disconnect at the start of round 2
- **Server: version logged at startup** — fb-server now prints its version and protocol to the log on startup, making it easier to confirm which binary is running

## v2.4.7

- **WebAssembly: game start fixed** — browser client now waits for all 40 level-sync messages to queue up before entering the game loop, preventing the immediate disconnect when a native client hosts and the web client joins

## v2.4.6

- **Menu animation fix** — graphics quality icon no longer attempts to load missing frames at startup (off-by-one in frame count guard)
- **macOS startup log fix** — suppressed spurious `[ERROR] [DEBUG] Parameter 'texture' is invalid` messages from SDL Metal renderer initialization

## v2.4.5

- **WebAssembly: join game fixed** — browser client now correctly joins multiplayer game rooms; macOS host can see the web player join
- **WebAssembly: join retry** — JOIN command automatically retries with a name suffix if the nickname is already in use (mirrors the existing CREATE retry behaviour)
- **Game room chat text color** — fixed chat messages appearing yellow on the web client

## v2.4.4

- **WebAssembly: public server list** — itch.io browser version now fetches and displays the public server list on the Net Game screen
- **Net Game loads instantly** — server list fetch and latency probing moved to a background thread (desktop); browser opens the screen immediately
- **WebAssembly: game creation fixed** — CREATE command now waits for server confirmation before entering the game room; automatically retries with a name suffix if the game name is already taken
- **Max colors** — "Colors" option renamed to "Max colors" in all game setup panels (2P, local multiplayer, LAN, net game)
- **Pause animation fix** — pause penguin animation now loads the correct frames (was off-by-one)
- **Stick effect asset fix** — missing `stick_effect_7-mini.png` added; array bounds corrected

## v2.3.1

- **Xbox controller support** — fully working in 1P and 2P local modes; bind any button in Settings → Keys
- **Reset controller defaults** — one-click reset to D-pad + A button layout per player in key bindings
- **Bubble centering fix** — all players now land at the same column when shooting straight up
- **Exit button** — replaced High Scores menu button with an Exit App button
- **Net game manual entry** — added visible Connect button; navigate with UP/DOWN, ENTER to select
- **Net game lobby text color** — fixed text appearing all red after a failed connection attempt
- **False local server in Net Game list** — fixed spurious "Local Server" entry appearing when no server is running
- **Net game keyboard** — keyboard no longer auto-opens when entering the manual IP/port entry screen; press ENTER on a field to open it
- **Android TV delete key** — improved backspace handling for text fields on Android 11+

## v2.3.0

- **Per-player lobby settings grid** — Max colors, Rows collapse, and Aim guide shown as a P1–P5 column grid; host navigates with arrow keys and Enter
- **Aim guide** — trajectory preview toggle per player
- **Row compression toggle** per player — disable rows collapsing for specific players
- **Local multiplayer** — 2 players on controllers (3–5 player local is WIP)
