# Arcade mode

Work in progress in this fork. Arcade mode turns the game into a coin-op
cabinet: a coin buys a credit, and a credit buys a run of 8 Exhibition
matches against CPU pairs. The run's prize money is its score. A finished or
abandoned run goes to name entry and a top 10 high score table.

Set `RECOMP_ARCADE=1` before the runner starts to turn it on. The rules
live in `recomp-runtime/arcade_model.c`, tested by `arcade_model_test.c`
without the game; `arcade_adapter.c` drives the game from them.

## Playing it (first version)

1. Press **5** to insert a coin, then START on the title screen. Without a
   credit START does nothing there.
2. Choose EXHIBITION, ONE PLAYER, and pick your girl, swimsuit and partner,
   then any opponents: arcade mode replaces the opponents and court each
   round once character select reaches the court step.
3. Each round's points to win follow the ladder below; a small overlay shows
   the round and score.
4. On a loss, CONTINUE? counts down from 10: insert a coin and press START
   to retry the round.
5. When the run ends, enter three letters if the score makes the table (up
   and down change the letter, A moves on, B goes back).

Progress is kept in `private/arcade.dat` (or `RECOMP_ARCADE_FILE`).

Not done yet: the ending movie, attract pages, the team select without
Exhibition's own screens, the second player, removing Quit and the
vacation entry from the menus, the service menu and button mapping.

## Rules

- **Coins and credits.** The coin switch is counted on its closing edge, with
  edges within 25 ms of the last coin ignored as bounce. Coins per credit and
  free play are operator settings.
- **Run.** START with a credit opens team select: the player picks a girl,
  her swimsuit and a partner. Then 8 rounds follow, each against a new CPU
  pair on a new court.
- **Difficulty.** Matches get longer and opponents a little stronger:

  | Round | Points to win | Opponents | Partner |
  | --- | --- | --- | --- |
  | 1 | 7 | Unwilling, Unwilling | Confident |
  | 2 | 7 | Unwilling, Unwilling | the game's own |
  | 3 to 5 | 7, 9, 9 | Unwilling, Normal | the game's own |
  | 6 | 11 | Normal, Normal | the game's own |
  | 7 | 11 | Confident, Unwilling | the game's own |
  | 8 | 15 | Confident, Normal | the game's own |

- **Continue.** A lost match shows a 10 second countdown. START with a credit
  retries the same round, keeping the score less an optional penalty. The
  countdown running out ends the run.
- **Ending.** Clearing round 8 plays the game's ending movie, then name
  entry.
- **Swimsuits.** Each cleared round gives the girl and her partner a
  swimsuit: one every girl can wear that neither owns yet, else one that one
  of them lacks. A girl who owns every shared suit gets one of her own three
  gift-only suits instead. Clearing all 8 rounds gives that run's shared suits
  to every girl. Awards live in the arcade file, never in a vacation save.
- **Second player.** A second player can join a run: take over the partner,
  replace the partner with a girl of their choosing, play a versus match, or
  (on linked cabinets) start their own run. In versus, the run's owner
  continues on a win. On a loss the owner is offered one rematch, and losing
  that or declining it ends their run; the challenger starts a new one.

## Arcade file

The arcade file holds swimsuit ownership, the high score table and coin, run
and clear counters. Its layout is a 4-byte `DXAR` tag, a version, the body
size, the body and an FNV-1a checksum of the body. A file that fails any
check is ignored and arcade mode starts fresh.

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

Exhibition pays no prize money, so the arcade score uses the vacation's win
bonus (`0x9BD60`): 150,000 for a shutout, otherwise (margin + 3) × 10,000,
with a margin of 1 when the game went past the points to win.

Character select asks an attitude for each CPU girl: a three-item list
(Unwilling, Usual, Confident; Usual is the default) after each CPU pick,
seen as UI log lists 1 to 3 in a One Player run. Where the choice is
stored, and how it reaches the match, is not found yet: the copy into the
match (`0xF3663`) moves only the girl and swimsuit, and no code points at
the label strings at `0x32008C` directly.

## Open work

- The ending movie: call `0xB4EA0` with eax = 8 and check that it returns
  only when the movie ends.
- Whether slots 2 and 3 accept human input, which co-op needs.
- Where character select stores each CPU girl's attitude, and where it
  lands in the match.
