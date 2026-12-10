# Arcade mode

Work in progress in this fork. Arcade mode turns the game into a coin-op
cabinet: a coin buys a credit, and a credit buys a run of 3, 6 or 8
matches against CPU pairs, played inside a vacation on the island (see
[Vacation base](#vacation-base); `RECOMP_ARCADE_BASE=exhibition` plays them
as Exhibition matches instead). The run's prize money is its score. A finished or
abandoned run goes to name entry and a top 10 high score table.

Set `RECOMP_ARCADE=1` before the runner starts to turn it on. The rules
live in `recomp-runtime/arcade_model.c`, tested by `arcade_model_test.c`
without the game; `arcade_adapter.c` drives the game from them.

## Playing it (first version)

1. Press **5** to insert a coin, then START on the title screen. Without a
   credit START does nothing there. With `RECOMP_ARCADE=1` the boot logos
   are skipped outright; the attract movie plays through with the coin
   prompt over it.
2. The game's menus are not used. START on the title (with a credit) opens
   arcade mode's own picker over the turning island, with the title held
   up (its step counter at `0x4D994C` kept below the fade) and every button
   hidden from the game. It asks for your girl, then your partner (left and right move, A or START confirms, B goes back a
   step; each step picks itself after 20 seconds). Arcade mode then writes
   the players as One Player's confirm does (you in slot 0 on port 0, your
   partner in slot 2), leaves the title as START does (`0x4D994A`), casts
   the round's opponents and court, and starts the match straight from the
   main menu, which shows only for a moment. Swimsuits are any the girl can wear
   for now. `RECOMP_ARCADE_GAME_SELECT=1` brings back the old walk through
   Exhibition, One Player and the game's character select.
3. Each round's points to win follow the ladder below; a small overlay shows
   the round and score.
4. The results show the score without their Again / Character Select /
   Quit buttons. A win moves on to the next round. On a loss, CONTINUE?
   counts down from 10: insert a coin and press START to replay the same
   match, on the same court against the same opponents in the same
   swimsuits.
5. When the run ends, enter three letters if the score makes the table (up
   and down change the letter, A moves on, B goes back). A run that won
   nothing skips name entry. The game then returns to the title screen and
   its attract loop.

Progress is kept in `private/arcade.dat` (or `RECOMP_ARCADE_FILE`).

Not done yet: the ending movie, attract pages, the second player, the
service menu and button mapping. Opponents wear any swimsuit they can wear;
limiting them to unlocked ones waits for a release.

## Rules

- **Coins and credits.** The coin switch is counted on its closing edge, with
  edges within 25 ms of the last coin ignored as bounce. Coins per credit and
  free play are operator settings. On free play the screens read FREE PLAY / PUSH
  START, and the coin button also works as START, so a cabinet's coin
  switch can stay wired as a plain button.
- **Operator menu.** F2 (the test/service switch arcade encoders and MAME
  use; the game window needs focus) opens it whenever no run is on. Up/down
  pick a row, left/right change it: coins per credit (1-9), free play,
  continue seconds (5-30), suits per round (1/2), the fixed trip, the
  trips offered (all three, two of them, or none), ATTRACT MOVIES and GAMEPLAY DEMO. A or START on RESET
  SCORES / RESET UNLOCKS clears the table / the arcade wardrobe and its
  initials. DONE, B or F2 again saves and closes. The game gets no buttons
  while it is open. Settings live in the arcade file (version 4) and survive
  restarts. Until the menu has saved once, `RECOMP_ARCADE_FREE_PLAY=1`,
  `RECOMP_ARCADE_ROUNDS` and `RECOMP_ARCADE_RUNS` set them; after that the
  file wins and those variables are ignored.
- **Clean attract** (ATTRACT MOVIES OFF, the default). For a public
  cabinet the game's opening movie is skipped as soon as it starts (covered
  meanwhile). It plays in scene 2, the CPU demo's scene: at boot
  (0 -> 8 for 15 frames -> 2) and then every other attract cycle (title,
  demo, title, movie, ...). The adapter tells them apart by the CRI
  decoder's frame count (`recomp_cri_movie_frames()`, counted in the colour
  convert hook): scene 2 is the movie while that count keeps rising. GAMEPLAY DEMO (on by default) keeps the CPU match demo, which
  shows the game being played; switched off too, attract is only the island
  pan with the title, scores, unlock and How to Play pages, and no girls
  show until someone puts a coin in or presses START.
- **Rating card.** The original game's ESRB rating (Mature 17+, its
  descriptors) as plain text, with a note that this edition is unrated:
  on plain black, 10 s at boot before anything else shows, then a 4 s page
  at the start of every island visit (the user's choice, 9 Dec 2026).
- **How to Play** has its own pages over the island fly-around (the
  user's choice, 8 Dec 2026): the CPU demo plays clean, with the coin
  prompt only. The live-caption layout (`view.live`) stays in arcade_ui,
  unused for now.
- **Display and quality.** RunArcade.cmd skips the launcher, so with
  `RECOMP_ARCADE=1` tools/run_game.py takes the launcher's saved display,
  quality and volume choices from `private/launcher.json` (resolution,
  MSAA/SMAA, upscaling, anisotropy, DLSS, frame rate, renderer, lighting
  extras, volume). It starts in borderless fullscreen unless the launcher
  saved Windowed. Gameplay choices there (title idle, demo cuts, free
  camera, unlocked swimsuits) are not taken. Variables already set win.
  Alt+Enter still switches fullscreen in game.
- **Run.** START with a credit opens team select: the player picks a girl,
  her swimsuit and a partner. Then the run's rounds follow, each against a
  new CPU pair on a new court.
- **Run length.** **Weekend Trip** 3 rounds, **Normal Vacation** 6 or
  **Extended Stay** 8. By default the player picks it after the girl and
  partner, in three columns with Weekend Trip highlighted first (left and
  right, A or START, or the 20 s timer picks the highlighted one; B goes
  back to the partner). The operator sets which lengths are offered and the
  preselected one: all, some, or one/none, which shows no choice
  (`RECOMP_ARCADE_RUNS`, e.g. `3,6,8` or `6`, and `RECOMP_ARCADE_ROUNDS` for
  the preselected one, until the operator menu has saved). A run keeps the
  length it started with. Time of day by
  round (morning / afternoon / evening): short 1/1/1, regular 2/2/2,
  extended 3/3/2. High score rows record the run's length ("ALL 6").
- **Difficulty.** Matches get longer and opponents a little stronger. Every
  length starts against two Unwilling opponents with a Confident partner
  (then the game's own mood) and ends on Confident + Normal; never two
  Confident.

  | Length | Points to win | Opponents by round |
  | --- | --- | --- |
  | Short (3) | 7, 7, 7 | UU, UN, CN |
  | Regular (6) | 7, 7, 7, 7, 11, 11 | UU, UN, UN, NN, CU, CN |
  | Extended (8) | 7, 7, 7, 9, 9, 11, 11, 15 | UU, UU, UN, UN, UN, NN, CU, CN |

  (U Unwilling, N Normal, C Confident.)

- **Bonus stages** scale with the length (`arcade_bonus_after_round`):
  short, Hopping after round 2; regular, Hopping after 2 and the casino
  after 4; extended, Hopping after 4 and the casino after 6.
- **Casino bonus.** The stake is the run's score so far, and a loss never
  costs anything. The player chooses: all of it on one hand, or split into
  three equal hands played in turn. Each hand's winnings are added to the
  score.

- **Continue.** A lost match shows a 10 second countdown. START with a credit
  retries the same round, keeping the score less an optional penalty. The
  countdown running out ends the run.
- **Ending.** Clearing the last round plays the game's ending movie, then name
  entry.
- **Swimsuits.** Each cleared round gives the girl and her partner a
  swimsuit by value (see Awards by value): one every girl can wear that
  neither owns yet, else one that one of them lacks. A girl who owns every shared suit gets one of her own three
  gift-only suits instead. Clearing every round of the run gives that run's shared suits
  to every girl. Awards live in the arcade file, never in a vacation save.
- **Second player.** A second player can join a run: take over the partner,
  replace the partner with a girl of their choosing, play a versus match, or
  (on linked cabinets) start their own run. In versus, the run's owner
  continues on a win. On a loss the owner is offered one rematch, and losing
  that or declining it ends their run; the challenger starts a new one.

## Arcade file

Each suit remembers who unlocked it first: a run's first unlocks (suits
nobody owned before) are signed with its three initials at name entry, and
the unlock grid can show them. Name entry is offered when a run ranks or
unlocked a suit first; otherwise GAME OVER. File version 3 stores the
initials and version 4 the operator settings; versions 1 to 3 still load.

The arcade file holds swimsuit ownership, the high score table and coin, run
and clear counters. Its layout is a 4-byte `DXAR` tag, a version, the body
size, the body and an FNV-1a checksum of the body. A file that fails any
check is ignored and arcade mode starts fresh. Version 2 adds the credits not
played yet and the coins towards the next one, so they survive a restart;
it is saved whenever they change. Version 1 files still load, with no credits.
The runner starts in the disc folder, so `run_game.py` sets
`RECOMP_ARCADE_FILE` to the checkout's `private/arcade.dat`.

## Guest contract

Found with CPU Exhibition runs that dumped and watched guest RAM, checked
against the generated code. Addresses are for the verified USA executable.

| Address | Meaning |
| --- | --- |
| `0x4D94FE`, `0x4D94FF` | Team 0 and team 1 score (team = slot & 1); zeroed by match setup `0x99580`, raised in `0x9A450` |
| `0x4D94FC` + team | Set to 1 when that team wins the match (`0x9A4D0`; match-over check `0x9B8B0`) |
| `0x4D9518` | Team that won the last rally; the winner once the match is over |
| `0x4D9502` | Serving team |
| `0x4D9504`, `0x4D9505` | Points to win and the score cap, set by match setup; any value written after setup is honoured (win by 2, up to the cap) |
| `0x9DB3D9` | Exhibition's points choice, an index into points `0x2A7A30` (7, 10, 15) and caps `0x2A7A34` (10, 12, 17) |
| `0x5D89CC`, `0x5D89D0` + team × 8 | Vacation play bonus and win bonus; only paid in vacations (`0x4D6FC0` = 1) to a team with a person |
| `0x000B4EA0` | Plays a movie, index in eax; table at `0x2C2448`, 8 is the US ending |
| `0x2A7A7C` | Character select's cursor (Kasumi, Hitomi, Helena, Leifang, Christie, Lisa, Tina, Ayane) to the girl index its choice records (`+1`) and the wear masks use |
| `0x2A7B00` | Character id for each girl index: Tina, Kasumi, Helena, Leifang, Ayane, Hitomi, Lisa, Christie |
| `0x9DAA48` + 2, + 8 | Character select's count of finished picks and its step (below) |
| `0x9DAA68` + slot × `0xB8` + 9 | That slot's CPU attitude: 0 Unwilling, 1 Usual, 2 Confident |
| `0x5C581A` | The main menu's list cursor (list 0); 1 is EXHIBITION |
| `0x9D9F6D` | Exhibition setup's cursor; 0 is One Player |
| `0x5DECE0` = 8 | The boot logos (storm, Team NINJA); START skips to the attract movie |

Exhibition pays no prize money, so the arcade score uses the vacation's win
bonus (`0x9BD60`): 150,000 for a shutout, otherwise (margin + 3) × 10,000,
with a margin of 1 when the game went past the points to win.

Character select asks an attitude for each CPU girl: a three-item list
(Unwilling, Usual, Confident; Usual is the default) after each CPU pick, UI
log list 2. The choice is stored at `+9` of the girl's choice record (0, 1
or 2): a One Player run that picked Unwilling, then Confident, for the
partner changed only that byte of slot 2's record, while the opponents
accepted at Usual kept 1. The byte stays through the match. How it reaches
the CPU's play is not found: the copy into the match (`0xF3663`) does not
read it, and the only code that indexes the records by `0xB8` is character
select's own (`0xEC...` to `0xF7...`). Arcade mode writes each round's
opponent attitudes there from the ladder all the same, as character select
would store them; whether they change the CPU's play is unverified.

Character select's picks: the player first (slot 0), then the partner
(slot 2), then the opponents (slots 1 and 3). The count at `0x9DAA4A` goes
from 0 to 3, and the step at `0x9DAA50` runs 0 (girl), 1 (swimsuit), 2
(attitude, CPU girls only), then 4 for the court. Arcade mode hands the
pad to the player while the count is below 2.

## Overlay screens

Arcade mode's own screens are overlays drawn while the game runs behind
them. `recomp-runtime/arcade_ui.c` turns a plain view of the arcade's state
(`ArcadeUiView`) into an overlay canvas (`overlay_canvas.h`): rounded
panels, gradients, outlined text, arcs, arrows, clips and sprite slots in
the overlay's 640 x 480 space. It reads no guest memory. The adapter
publishes the canvas each frame with `recomp_overlay_canvas_publish()`, and
the presenter's ImGui drawer (`overlay_imgui_panel.cpp`) draws it on the
window after the game's frame, so the game never reads it back.

| Screen | Behind it | Layout |
| --- | --- | --- |
| Title | island fly-around (scene 4) | only INSERT COIN (PUSH START with a credit) blinking at the bottom centre, no backing |
| High scores | island, dimmed | full panel: rank, name, player & partner, rounds, score |
| Unlock grid | island, dimmed | one girl a page: only the suits she owns, in item order, each signed with the initials of whoever unlocked it first, then "N MORE TO UNLOCK"; owned / total |
| How to Play | island, dimmed | one lesson every other island visit, taking turns with the unlock grid (serving, receive & toss, spike & block, rules & scoring): a moving side view of the court and the steps with HIT / PASS / stick badges |
| Rating card | plain black | 10 s at boot, then 4 s at the start of each island visit: the original game's ESRB rating (Mature 17+; Gambling, Mature Sexual Themes, Nudity; esrb.org rating 8572) as plain text, no ESRB marks, and that this edition is unrated. Attract pages show no girls: high scores and unlock pages use names only |
| Credits | a still shot facing the shore | a full clear, after name entry (so a winner can sign and walk away): a light card with the trip's accomplishments (rounds, swimsuits won, continues, final score), then the roll (team, cast, who made what, QR pause, notice); `arcade_ui_credits_frames` in all, under the ending song (bgm.afs 6) |

The credits pause 15 s on two QR codes, the original project (github.com/NoRain211/doaxvb-re) and the arcade edition (github.com/Hatdagger/doaxvb-re-arcade), then show an unofficial fan project notice. The codes live in `recomp-runtime/arcade_qr.h`, generated by `tools/arcade-qr/gen.js` (needs the `qrcode` npm package); both were checked to decode from a screenshot of the preview.
| Pick girl, pick partner | airplane window (place 0), or a drawn backdrop (`cover`) | step badge, timer, row of eight cards, the girl's name large, a profile with four 0-10 ratings (Power, Serve, Reach, Speed) read from the match's per-girl table at `0x2BDAF8` (+0x12 strength class, +0x13 hard-serve chance, +0x0C reach, +0x04 court zone), and her strongest and weakest |
| Round intro, match tag | court | ROUND n / FINAL ROUND, points to win, opponents, round pips; in play the run's score at the top centre and R n/8 in the window's top right corner, no backing |
| Round clear | court, after the match | one strip over the game's results score panel (y 286..372): ROUND n CLEAR!, prize and score counting up, the new swimsuit; the girls' comment above and its subtitle line (y 422..442) below stay visible |
| Continue | court, dimmed | countdown ring, INSERT COIN / PUSH START |
| Hopping bonus | pool (place 16) | Nice Points, Clear Points (none after a fall), bonus, score |
| Casino bet, payout | casino (place 8) | bet capped at the score; a loss costs nothing |
| Name entry, game over | beach after the ending | rank, score, three letter boxes; the girl stays visible in the middle |
| Operator | none | coins per credit, free play, continue time, suits per round, resets, bookkeeping |

The high score and unlock pages show only while the island flies around; over the attract movie only the coin prompt blinks, and each fly-around starts on the title page. No screen offers quit or back-out. Portraits and swimsuit icons are sprite
slots: until their textures are mapped from the user's disc, the painter
draws a coloured disc or tile. With arcade mode on, the runner names
`recomp_overlay_game_skin()` (`overlay_skin_game.c`) as the overlay's skin
loader: when the presenter builds its fonts it reads the game's italic menu
font and small rounded panel from the imported disc through `game_font.c`
(the working directory, or `RECOMP_DISC_DIR`) and bakes them into ImGui's
font atlas. Text is then drawn in the game's lettering (lower case borrows
the capitals where the font has none), and `RECOMP_CANVAS_PANEL` items as
the game's 9-slice panel with its shadow, the white fill tinted top to
bottom. If the disc cannot be read, a system font
(`RECOMP_OVERLAY_FONT`, `RECOMP_OVERLAY_FONT_DISPLAY`) and drawn panels
stand in. Nothing from the game is shipped.

Pick screens run over the title's turning island with a transparent
background; the cards follow character select's order (Kasumi, Hitomi,
Helena, Leifang, Christie, Lisa, Tina, Ayane). `ARCADE_UI_TRANSITION` is
black that fades in over 12 frames and then holds, for the loads between
the picks and a match and between rounds. Card portraits come from
`private/arcade-portraits/<Girl>.tga` (uncompressed 24- or 32-bit TGA, any
size; the top-centre square is used, scaled to at most 160 pixels;
`RECOMP_ARCADE_PORTRAITS` names another folder), made by the user with the
model viewer and never shipped; a coloured disc with the initial stands in.

The How to Play lessons follow the game's manual, put in the cabinet's
terms: HIT is the button that returns the ball to the other side, PASS the
one that passes to your partner, and the stick. Still to check live in
Digital control mode: which way the stick picks the underhand and jump
serves (the manual's scan is unclear: the lessons say back and forward),
and whether the manual's "press firmly" (Two Attack, high toss to the net)
is a hold or a second button there.

### Browser preview

`tools/arcade-ui-preview/build.sh [out.html]` compiles `arcade_ui.c`,
`arcade_model.c` and `overlay_canvas.c` to WebAssembly (clang with the
wasm32 target and wasm-ld) and embeds them in one HTML file. The page runs
a whole arcade run with made-up match results through the real model and
paints each frame's canvas over a sketch of the scene that would be behind
it. Keyboard: arrows, Z X C V for A B X Y, Enter START, Shift SELECT, 5
coin. The output is a build product: do not commit it.

## Vacation base

By default a run is played inside a fresh vacation, so the matches,
the time of day, the island and the bonus games are the game's own. The
Exhibition flow of [Playing it](#playing-it-first-version) stays as a
fallback with `RECOMP_ARCADE_BASE=exhibition`. The adapter's vacation code
is the "Vacation base" section of `arcade_adapter.c`; the place jumps it
uses are in `arcade_vacation.c` ([Vacation place jumps](#vacation-place-jumps)).

**Saves.** On the vacation base the runner gives the run its own save
session (`recomp_save_set_session("arcade")`, so saves go to
`.recomp-storage/arcade/partition1`) and empties it at each start: a
player's own vacations and profile are never read or written. The game
saves the profile, which holds the vacations, after matches, so from the
second run of a launch Vacation 1 is taken: the adapter picks *Delete a
saved game* in its prompt and answers *Yes*, then *New Game*.

**Start.** After our picker (the game's menus stay hidden behind
TRANSITION) the adapter chooses GO TO ZACK ISLAND (main menu item 0), the
first vacation row and *New Game* in the save prompt (list widget 2; list
widgets start at `0x5C5800`, `0xD0` apart: `+0x1A` cursor, `+0x5C` count,
`+0x60` item texts, `+0x88` phase, 2 open). When the game marks the new
vacation (`0x9D9939` = `0xFE`), the adapter calls the vacation's start
`0xCA340` with the picked girl's index and holds the time index
(`0x9D9937`, copy `0x9D9938`) at day 2: day 2 has no tutorial or
arrival talks and no airplane screen, and the map opens. The map still
opens with the girl's own line of the day in the message window (state
`0x5C5BA0`, 7 while a line waits; mode `0x5C6078`, 2 shown, 6 hidden). A
jump to volleyball does not close it, and its box stayed drawn through the
whole first match. On the way to each match, behind TRANSITION, the
adapter sets the mode to 6 and the state to 0, as the window's own update
(`0x8EF30`) does when the mode leaves 2. (Pressing A for it does not work:
the map takes the press and walks into a place. The dialog flag
`0x5C5FED` stays set and does not show the box.) While TRANSITION covers a run's loads
the game's sound output is muted (`recomp_dsound_service_adapter_set_muted`,
host output only), so the menu clicks of the walk to the island are not
heard; the log counts the Play calls it hid.

**Time of day.** Each frame the index is held at day 2 and the round's part
of the day (`arcade_round_time_of_day`); off the court the drawn part
(`0x41EFEB`) is written too. The game advances the index at a match's end
(`0xCA708`), so while a round's results show the index is held one part
back and the game's own step lands on it.

**Rounds.** Before each round the adapter writes the girl records
(`0x9D85DE` + `0xFE` × girl: `+0xEE` map location, `+0xEF` partner, `0xFE`
none, `+0xF5` + girl affinity): the team as each other's partners with
affinity at least 70, the round's two opponents together at the beach of
the drawn court (courts 0-2 Niki, 3-5 Private, 6-7 Jungle, 9 Bass), and
everyone else at Poolside alone. It moves the map cursor (`0x3AF875`) to
that beach and jumps the island to volleyball (place 11, a child of the
map). The match then runs inside the island scene; its points to win and
the hidden buttons are set as on Exhibition. The vacation's own results
scene plays out with nothing of ours over it (the user's choice, 9 Dec
2026); it waits for A, which the adapter presses at 10 s (forced closed at
15 s). ROUND CLEAR then shows over the map for 4 s before the next round
or a bonus. On a loss, CONTINUE? sits in a band at the top of the screen
over the results, undimmed, and full screen once they close. A continue
taken while the results are still up presses A at once, so they close
before the walk back to the map.

**Hopping bonus** (after the round `arcade_bonus_after_round` names): map,
pool, hopping (place 16). The adapter presses START at the wait
(`0xB3C3C0` = 0); the player hops with the game's own controls. State 7 is
a crossing done (its running points, `0x5DEE20`, end at 2500 for the
clear), 6 a fall. Two crossings, or a fall, end it: the adapter sets the
game's done flag (`0x2F5E58` = 1), and the game itself returns to the pool.
The bonus is the Nice Points, plus 50,000 for clearing both
(`arcade_hopping_bonus`), shown on HOPPING BONUS for 7 s.

**Casino bonus.** Map, pool by day, Casino (place 8), blackjack (game
`0x41F1EE` = 2). The player picks one hand with the whole score or three
of a third each (`arcade_casino_stake`). At each betting step (`0x41F1F1` =
0) the adapter writes the money (`0x41F1D8`) and bet (`0x41F1E8`) to the
stake and deals (X); the player plays the hand with the game's controls (A
hit, B stand, X double, Y surrender). The hand settles when the table phase
(`0x41F1F0`) shows 1 for a frame; the winnings are what the money gained
beyond the stake (`arcade_casino_winnings`), so a loss costs nothing, and
BONUS_PAYOUT shows them for 4 s. After the last hand the adapter goes back
to the map.

**End.** A lost round goes to CONTINUE as before; a continue replays the
round on the same court. Name entry and the finale follow the run's end;
then the adapter writes `0x4D72E3` = `0xFF` on the map, which ends the
visit as a finished vacation does, and the game returns to the title.

**Seams** (generated game code the adapter calls or writes, to replace
with readable source): the vacation start `0xCA340`, the island goto
`0xF2A90` and back `0xF2B50`, the end-of-visit byte `0x4D72E3`, and the
casino and hopping state bytes above, and the message window's state and mode.

**Open.** The run's swimsuits and the opponents' attitude are not yet
applied to vacation matches; the finale has no shore shot here (a plain
backdrop instead); the casino
camera sits oddly; the game's own Hopping and blackjack controls show their
own prompts under TRANSITION.

## Vacation place jumps

`arcade_vacation.c` moves a vacation straight to an island place. The
island's places are the states of a machine at `0x9D9D80` (current place,
history, phase at `+0x20`: 1 running), with its table at `0x2A8148`; the
vacation menus reuse the same block with table `0x2A78B0`. Seam: the
adapter calls the game's goto wrapper `0xF2A90(place)`, the call every map
and hub menu choice makes (it clears the transition kind at `0x9D9D98`,
then enters the child through `0xF2C10`), through `recomp_dispatch`, one
parent-to-child step per frame on which the machine is running and
updating, never at night. Place 5 is one hub with a menu: the pool by
day, the hotel at night (map cursor 7, Poolside). Its menu (`0xD9020`;
option ids at `0x9D60D0 + 0x14`, the chosen one at `+0x4E`) sends id 6 to
the Casino (8) and id 5 to hopping (16); the map itself never goes to 8.
Seen working: map to pool (5), pool to hopping (16), and at night the
hotel menu to the Casino through the game's own menu. Place 10 is leaving
the island (the hub's Quit, or a day past 14), not the hotel: it waits on
a talk and then ends the visit, which is why jumping there hung. A place
entered from the wrong parent keeps the old scene (map to hopping
crashed). The Casino jump by day (map, pool, Casino) is not yet seen live,
and the night rule still blocks it at the hotel.
`RECOMP_ARCADE_VACATION_GOTO=N` asks for one jump at start, for tests.

## Game font

`game_font.c` reads the menu font and panel pieces from the player's disc
at run time: the UI pack is entry 106 of `datadvd.afs` (XPR0; font pages
are swizzled A8, panel pieces P8) and the XBE's sprite table `0x3177A0` and
Latin-1 character map `0x31E578` give each glyph's rectangle. Nothing
draws with it yet.

## Courts by time of day

Court table at 0x2A7A40 (stage byte first, then 0, a text id 0x1CF-0x1D8, another id).

| Court | Place | Time | Stage |
| --- | --- | --- | --- |
| 0 | Zack Island beach | morning (unverified) | 39 |
| 1 | Zack Island beach | afternoon | 4 |
| 2 | Zack Island beach | evening | 5 |
| 3 | Private Beach (rock arch) | morning (unverified) | 40 |
| 4 | Private Beach (rock arch) | afternoon | 6 |
| 5 | Private Beach (rock arch) | evening | 7 |
| 6 | Jungle | morning (unverified) | 41 |
| 7 | Jungle | afternoon | 8 |
| 8 | Jungle | evening | 9 |
| 9 | Bass Island (probably) | afternoon only | 11 |

`court_for_round()` uses {0,3,6} for rounds 1-3, {1,4,7,9} for rounds 4-6
and {2,5} for rounds 7-8 (no jungle in the evening), never the same court
twice in a row. Stages 39-41 are called "dusk" by the model viewer; they
are read as morning because 5/7/9 are the known evening stages.

## Vacation match: what is known

- Girl records 0x9D85DE, 0xFE per girl: +0xEE map location, +0xEF partner
  girl index (0xFE none). A beach has a waiting pair when two non-team girls
  share a location. 0xC45B0(out, location) lists them (count 0x9D62E1,
  girls from 0x9D62E3), leaving out the player (0x9D9939 via 0xEF330) and
  her partner.
- Map leave handler 0xD1410: beach when descriptor +2 is 2 or 7; picks the
  talker, then pushes talk-wait state 0xEF880 via 0xEF410 onto 0x9D9DBC
  (count 0x9D9DE0); the wait ends on 0x5C6214==5 or 0x5C6203<0xFF. Where
  teams are written after the answer is still open.
- Place 11 enter 0xCD5D0 writes 0x4D6FF0=0 and TEAM_HUMAN=1, then calls
  0xEE0C0, 0xA1C80, 0x99160: the four slots at 0x4D6FF0 (0xBC each) must
  hold the teams before goto(11). Candidate recipe (untested): fill the slots
  as cast_round does, set COURT_CHOICE 0x9DADD9 and 0x4D6FC0=1, goto(11).
- Per-play bonus 0x9BD00 (slot al, amount edx) pays only with 0x4D6FC0==1,
  a person on the team and in the slot; adds to 0x5D89CC+team*8. Vacation
  shows a floating "+N" via 0x8A1B0, one popup per team at
  0x5C5310+team*0x3C (+0 shown, +2 points, +8 world position from
  0x4D6710+slot*0x200, +0x28 text).
- Results wait 0x5D89C4: writing 0 closes the results. Likely the hook for
  the 15 s auto-close of the vacation's post-match screens.
- Open: the partner's mood (Confident/Normal/Unwilling) byte, and what
  closes the vacation results (see below).

### Vacation probe, 8 Dec 2026

One headless run on a throwaway disc root (a new vacation as Kasumi, Day 1
morning), RAM dumped before and after the steps below. A pair was placed by
writing girl records (Helena and Hitomi to Niki Beach, partnered to each
other); the map then offered "Play with them" and "Partner with Helena". The
match's end was forced by writing our score (7) and TEAM_WON for team 0.
Forced state is a hypothesis: each item needs a played match to confirm.

- **Affinity.** Girl record `+0xF5 + girl index` is one byte per other girl,
  0 to 100 (`0x64`); a girl's own entry is 0. Day 1 values were 0, 30, 50,
  70 and 100. Lisa's row toward Kasumi read 70 (the vacation's nice-points
  floor) and Kasumi's row toward Lisa 70. Which direction the game reads is
  not settled: after the forced 7-0 win Kasumi's row dropped 5 toward Lisa
  and Tina (70 to 65, 30 to 25) while Lisa's row stayed, and the two
  opponents' rows toward each other rose 5 (70 to 75). A played loss and
  win are needed to tell how close matches move it. Girl record `+0xF1`
  (signed, `0xFC` = -4) rose by 1 for Helena and Ayane over the match; it
  is a mood candidate, not confirmed. `+0xF0` (0 to 5) did not change.
- **Accepting a pair (the invitation diff).** Choosing "Play with them" goes
  straight to place 11; character select's block `0x9DAA68` and
  `COURT_CHOICE` `0x9DADD9` are not written (the court came from the beach
  and the time: Niki Beach in the morning, court 0). What changed:
  - Slots `0x4D6FF0` (0xBC each): `+0` 0 for the person, 1 for a CPU;
    `+1` character id (`0x2A7B00` maps girl index to it: Kasumi 5, Lisa 15,
    Helena 7, Hitomi 14); `+2` swimsuit; `+3`, `+4` the slot number; `+5` 1.
    Slot order is player, opponent, partner, opponent (team = slot & 1).
  - The same character ids at `0x4CA49C` and `0x5E5FE0` (a byte per slot),
    `0x5DECBD` (every 8 bytes), and per team at `0x4D9640` (character id,
    swimsuit pairs: team 0 then team 1).
  - `TEAM_HUMAN` block `0x4D9658`: `+3` `0xFF`, `+0x0B`, `+0x0D`..`+0x0F` 1,
    `+0x0C` `0xFF`. `0x4D6FD1`..`0x4D6FD3` became 1. Points 7, cap 10 at
    `0x4D9504`.
  - The pair's and the player team's `+0xEE` location became the beach.
  Recipe to try: the place-11 recipe above with these slot fields, the
  player's character id at `0x9D9939`, and the four girls' `+0xEE` set to
  the beach, from the map by day.
- **After the match.** With no button pressed: the results wait `0x5D89C4`
  went to 1200 as the match ended (between rallies it counts down from
  about 60), back to 0 after 322 frames, then the day part advanced
  (`0x9D9937` 0 to 1) and place 11 returned to the map (place 1) 30 frames
  later. No other screen showed in that window (no prize panel was seen in
  the log; the screenshots taken missed it). Writing 0 to the results wait
  should close the results early, as in Exhibition.

## Credits finale: the flow

A full clear: the run's suits are shared, then name entry (when the run
ranks or unlocked a suit first), so the winner can sign and walk away. The
unlocks are signed and the run finished; then the credits roll on their own
for `arcade_ui_credits_frames()` (the recap card first, then the roll with
its QR pause), and the high score page follows with the new rank lit. START
or A skips the rest. The adapter keeps a copy of the run for the recap card,
since finishing resets it. The match's results stay up behind the finale
(the title's attract movie would play its sound) and are quit when it ends.
From name entry on, the camera holds the last court's sunset shore shot
(stage 5 or 7 pose, see Finale shore shot) with every girl hidden (the
user's choice, 9 Dec 2026: no girls in the end shot) and the game's HUD
gone. The match is not frozen, since the pads are only read while it runs,
so the sea moves. Without the shot (a game over, the vacation base, or the
game has left the match) name entry, the credits and the finale's high
scores stand on the plain sky and sea backdrop, so no girl shows behind
them.

## Credits finale: what is on the disc

For a full-clear finale that rolls credits over the ending song instead of
playing the ending movie. Static look at the USA disc, 8 Dec 2026.

- **No staff roll outside the movie.** The XBE has no staff or credit text
  (no "STAFF", "Producer", "Director", "Special Thanks", names), and neither
  do `datadvd.afs` or `datahdd.afs` as ASCII or UTF-16. The only ending
  material is the movie `7_DOAX_END_US.sfd` (`7_DOAX_END.sfd` for the other
  region), path strings at `0x241E38` / `0x241E65`, played through the movie
  table at `0x2C2448` (index 8, the US ending; read at `0xB510E`,
  `0xB5205`). Whatever credits it shows are in its video. Arcade credits
  have to be our own text, drawn by the overlay.
- **The ending song is a separate BGM file.** `bgm.afs` (23 CRI ADX
  members, no name table; members 0-18 are 44.1 kHz stereo songs of 2.7 to
  5.5 minutes, 19-22 are short jingles) holds it as **member 6** (230.6 s).
  The movie's own audio is ADX, 48 kHz stereo, 208.2 s (stream `0xC0`,
  video `0xE0`): its loudness envelope from 57 s into the movie matches
  member 6's opening (correlation 0.97; every other member 0.55 or less).
  So the song can play by itself, with no movie, as long as the game's BGM
  path can be asked for member 6.
- **How BGM is opened.** The AFS table at `0x2C2504` (`0x1C` bytes per
  archive: `z:\datahdd.afs`, `d:\datadvd.afs`, `d:\bgm.afs` at `0x2C2554`
  with archive id 2 at `0x2C254C`) is set up in `0xB48F0`. The radio's
  player starts a playlist song in `0xB8F70` (playlist entry `+0xC` is the
  song id; see native-audio.md). That function goes through virtual calls,
  so how a song id maps to a `bgm.afs` member is not traced yet; that is the
  next static step, or a live run that logs `ADXF_OpenAfs` archive and
  member while the radio plays.
- **Movie audio without its video** is a fallback: the `.sfd` is CRI Sofdec
  (MPEG-1 video plus an ADX audio stream), so hiding the video means drawing
  over the movie's frames. Playing member 6 through the BGM player avoids it.

### Finale camera hold

The runtime side of the still sunset shot (`free_camera_adapter.h`):

- `recomp_free_camera_hold(eye, target, fov)` puts the pose in the game's
  camera object at every camera build (`0x23B10`) until
  `recomp_free_camera_release()`; fov <= 0 keeps the game's. It hides the
  game's 2D overlay (task `0x8A970`) and the free camera's panel, and
  leaves the controller to the game and the arcade.
- `recomp_scene_hide_girls(mask)` hides the match slots whose bits are set
  (bit n is slot n: player, opponent, partner, opponent) by moving their
  skeletons 100 units below the ground after each skeleton build
  (`0xB01E0`); 0 shows them again.
- In arcade mode both hooks and the task-switch hook are installed without
  `RECOMP_FREE_CAMERA`, so `recomp_scene_freeze_set(true)` also works there.
- Checked headless on stage 5 (8 Dec 2026), arcade mode without the free
  camera: the pose held, the score and portraits were gone, mask `0x0E`
  left only the player's girl, and the sea kept moving with the match
  frozen while she stood still.
- Open: while frozen the game's pad poll does not run, so the arcade sees
  no input for name entry unless the finale samples the pads itself (as
  the free camera's frame hook does) or holds the match without freezing.
- `RECOMP_FINALE_TEST=stage` (or `net`, from behind the net) is a
  debug-only switch: it sets every court to stage 5, then 240 camera builds
  into a match holds the pose, hides slots 1 to 3 and freezes. It goes once
  the finale calls the hold.

## Swimsuit prices

Static read of the USA XBE's item records (table `0x3003E8`, a pointer per
item id to 28 bytes), 8 Dec 2026. For swimsuits (`[0]` = 2, `[1]` = 0):

| Offset | Type | Meaning |
| --- | --- | --- |
| `+4` | u32 | 1 for a shop suit, 8 for a gift-only suit |
| `+8` | u32 | Price in Zack dollars (bunny suits 34 and 36: 500,000) |
| `+12` | u8 | `0xFF` |
| `+14` | u8 | 5 for a shop suit, 1 for a gift-only suit |
| `+16` | u8 | Wear mask, a bit per girl in inventory order |
| `+17` | u8 | `0xFF` for a shop suit, 0 for a gift-only suit |
| `+18` | 8 × u8 | One value per girl, 0 to 4 (meaning not yet known) |

There are 328 swimsuits. The 24 gift-only suits (three per girl, a
one-girl mask) all have price 1. The 304 shared suits (mask `0xFF`) cost
5,000 to 1,000,000: 117 under 50,000, 46 from 50,000, 43 from 100,000, 66
from 200,000 and 32 at 500,000 or more (16 at 500,000, 7 at 550,000, 8 at
600,000, and one, id 283, at 1,000,000). Suits usually come in sets of 3 to
5 consecutive ids at one price. Which days the Sports Shop stocks each suit
is not read here.

### Awards by value

Each award goes cheapest first (random among equal prices), new to both
girls first, then one either lacks:

- **Floor by trip:** Weekend Trip 0, Normal Vacation 50,000, Extended Stay
  200,000. Suits from the floor up come first, then cheaper ones.
- **Top tier** (500,000 and up): only as the first award of an Extended
  Stay's last round, one per trip. If the operator offers no Extended Stay,
  the top tier opens on any trip once every cheaper shared suit is owned.
- **Gift-only suits** come after every shared suit the girl can get.

## Finale shore shot

The end screen (name entry, accomplishments, credits) sits over a still
camera facing the sea at sunset. Headless probe, 8 Dec 2026: an arcade
round 1 with every court's stage byte in the court table set to the stage
under test, then the free camera held at a fixed pose. One run per stage.
Forced state is a hypothesis; the poses below were checked only by
screenshot.

- **Holding a pose from code.** In the free camera's camera build hook
  (`build_camera()`, `free_camera_adapter.c`), with the camera active and
  started: write `state.camera.position`, then
  `recomp_free_camera_look_at(&state.camera, target)`, and optionally
  `state.camera.fov`, every build. The free camera's own write puts it into
  the game's camera object (`0x41A800`, eye `+0x180`, target `+0x190`, fov
  `+0x1B0`). A finale would add a small call, such as
  `recomp_free_camera_hold(eye, target, fov)`, that turns the camera on and
  keeps the pose until it is released.
- **Hiding the HUD and the panel.** `recomp_scene_freeze_set_overlay_hidden(true)`
  declines the overlay task `0x8A970` (score, portraits, captions), and
  `state.panel_hidden = true` hides the free camera's own panel. Both held
  for the whole probe; the runtime screenshot never includes the panel.
  The arcade overlay (`arcade_ui_draw()`) draws on top, so our text still
  shows.
- **Waves while frozen.** `recomp_scene_freeze_set(true)` keeps only the
  drawing tasks (`0xB42B0` and the overlay) running. The sea, the clouds
  and the palm fronds kept moving while frozen: two frames 1.5 s apart
  differed over the sea as much as when not frozen. The girls held their
  places (a small change in their area, not yet told apart from idle
  motion). So freezing the match gives a still scene with live water.

| Stage | Place | Eye (x y z) | Target (x y z) | View |
| --- | --- | --- | --- | --- |
| 5 | Zack Island beach, evening | 6 1.6 -2 | -4 1.0 40 | Sun low over the sea, rock spires left, one palm, waves on the sand |
| 5 | Zack Island beach, evening | 0 2.5 -12 | 0 1.0 40 | The net in front of the sea, the four girls, palms, what looks like a spare ball on the sand |
| 7 | Private Beach, evening | 0 2.5 -12 | 0 1.5 40 | The net with vines, the sea, the sunset through the rock arch |
| 12 | Sunset court in the sea | 0 1.6 -20 | 0 1.2 40 | The net standing in shallow water, sunset clouds; no shore |

Fov is left at the game's value (0.47 to 0.62). +z faces the sea on both
beach stages. The game's own match camera at the start of stage 5 sits at
eye (-6.5, 1.6, -7.7) looking at (-1.2, 1.5, -3.4).

- **Stage 12** is not in the court table: the arcade never plays it. It is
  a court out in the shallows, with water all round, so it gives no shore
  line. Stages 5 and 7 are the evening courts 2 and 5.
- **Props already in the stage.** Stage 5: the net, palms, thatched huts
  and umbrellas, red loungers, a boat at the waterline, rocks, and what looks like a
  second ball on the sand right of the court (not checked). Stage 7: the net on vine-wrapped
  posts, palms, rocks along the waterline, the arch. Stage 12: only the net.
- **Ball.** Before the serve the server holds the ball, so a frozen serve
  keeps it still in her hands. Writing the translation of the matrix at
  `0x4D5680` while frozen did not move any ball, so it is not the matrix
  the ball draws with (or it is rebuilt each draw). Placing a ball freely
  needs the ball's draw call found and its world matrix set there.
- **Players.** Not tried here. The model viewer hides a girl by moving her
  skeleton 100 units below the ground after the skeleton build
  (`0xB01E0`); the same could hide three girls and keep the run's girl, or
  all four for an empty shore.

## Open work

- The ending movie: call `0xB4EA0` with eax = 8 and check that it returns
  only when the movie ends.
- Whether slots 2 and 3 accept human input, which co-op needs.
- Whether the attitude byte at choice record `+9` changes how the CPU
  plays, and where the match reads it.
- Draw the overlay's text and panels with `game_font.c`; map the portrait
  and swimsuit icon textures.
- Place jumps: the Casino by day, live; the hotel at night once the hotel's
  talks are over; a volleyball match (the beach invitation sets the teams
  first: the two girls the map finds at the beach, `0x9D62E3`, count at
  `0x9D62E1`).
- The adapter draws the attract pages, round intro, match tag, round
  clear, continue, name entry and game over with `arcade_ui_draw()`; team
  select still shows the text overlay over the game's own character
  select. Move the pick screens, bonus screens and operator menu over as
  the vacation-backbone flow and a service button land.
