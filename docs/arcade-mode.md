# Arcade mode

Work in progress in this fork. Arcade mode turns the game into a coin-op
cabinet: a coin buys a credit, and a credit buys a run of 8 Exhibition
matches against CPU pairs. The run's prize money is its score. A finished or
abandoned run goes to name entry and a top 10 high score table.

Only the rules exist so far, in `recomp-runtime/arcade_model.c`, tested by
`arcade_model_test.c` without the game. The adapter that drives the game
from these rules comes next and needs the guest addresses listed under
[Open work](#open-work).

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

## Open work

Guest addresses and behavior still to be found on a local build:

- the byte that says which team won a match, and the match's prize money,
  if Exhibition pays any;
- the attitude byte in character select's choice records (`0x9DAA68`,
  `0xB8` bytes each) and the points-to-win setting;
- how to start the ending movie from outside a vacation;
- whether slots 2 and 3 accept human input, which co-op needs.
