# Computer players and bot training

The computer players (src/core/tn_bot.c) look at every place the falling piece fits, score the
field it would leave (summed column heights, lines cleared, holes, bumpiness, and an open well
for a tetris) and steer the piece there; specials go on the opponent with the highest stack,
helpful ones on themselves. What makes one bot differ from another is a parameter set
(`tn_bot_params`): time between moves, chance of a misplaced piece and the five weights.

## The roster

The lobby offers six of them, `tn_bot_roster` (bots/registry.json is the same list in the
Warpzone kit's registry format):

| id       | think  | mistakes | weights                      | rating (games) |
|----------|--------|----------|------------------------------|----------------|
| beginner | 420 ms | 60 %     | classic (El-Tetris style)    | 1258 (1884)    |
| easy     | 420 ms | 25 %     | classic                      | 1935 (1900)    |
| normal   | 210 ms | 6 %      | classic                      | 2227 (1959)    |
| skilled  | 150 ms | 2 %      | classic                      | 2518 (1997)    |
| hard     | 95 ms  | 0 %      | classic                      | 2740 (1895)    |
| expert   | 70 ms  | 0 %      | tuned: height 628, well 111  | 3014 (1885)    |

(classic: height 510, lines 760, holes 357, bumpiness 184, no well; helpful specials on
themselves above a stack of 8, harmful ones at once.) Ratings: train --rounds 30
--per-round 96 --seed 42, 2880 matches, 156 h of play in 5 minutes on 12 threads.

What self-play showed (2026-11-24): a slower bot is not a weaker one between bots. Pieces
come only as fast as gravity or the player brings them, so a slow bot fills its field more
slowly; the first Beginner (640 ms, 40 % mistakes) rated above Easy, and a 900 ms one higher
still. Beginner now plays at Easy's speed with more misplaced pieces. The placement weights
are on a broad plateau: 30 rounds of tuning found nothing better than the classic ones (the
best scored 0.500 in 512 fresh games); with the well weight in the search, Expert's weights
won 54.3 % of 512 fresh games. Saving harmful specials up (sp_hoard > 1) never helped.
All of this is bot against bot; nobody has measured the strengths against people.

The enum numbers 0..2 stay easy/normal/hard because settings sync and older versions store
them; settings.ini stores the id. The lobby (RB/E) steps through them by rating, weakest first,
and shows the rating next to the name: "Hard (1620)".

## Headless self-play

`gtetrinet-ng-selfplay` (tools/selfplay, built on Linux next to the server, not shipped) plays
matches without window, sound or sleeping: the real server and one real client per seat over
loopback (src/core/tn_selfplay.c), in 10 ms steps of simulated time, with the messages of a
step handed on until nothing moves. That makes a match a function of its seed (the same seed
plays the same game, whatever the thread count) at a few hundred times real time per core.
A match still running after 15 minutes of play ends in a tie for everybody still in.

    gtetrinet-ng-selfplay train --rounds 30 --per-round 96 --seed 42 --book bots/ratings.json \
        --registry bots/registry.json --write-ratings src/core/tn_bot_ratings.inc
    gtetrinet-ng-selfplay tune --from expert --iterations 40 --games 96 --seed 7
    gtetrinet-ng-selfplay match --bot hard --seats 6 --seed 1 --scenario 1

**train** rates the roster: rounds cycle 1 vs 1 and free-for-alls of four and six, matches
alternate classic 1.13 and TetriNET 2 rules. The rating is the Warpzone kit's (crates/kit
bots.rs, ported to C in src/core/tn_rating.c because the game links only the kit's C library):
OpenSkill Weng–Lin Plackett–Luce with openskill's defaults and tau = 25/300, places from the
order players went out, the kit's SelfPlay schedule (seat 0 to the least-played bot, the others
close in rating) and seeds (SplitMix64, `seed_for`). The display value is the kit's
`1500 + 40 * (mu - 3 sigma)`. It writes the book (bots/ratings.json, the kit's RatingBook
format) and src/core/tn_bot_ratings.inc, which the game compiles in.

**tune** is the training: a (1+1) search over the five weights. A candidate (one or two
weights changed) plays the current best in 1 vs 1 matches, every seed with seats swapped and
both rule sets, and replaces it when it scores at least 55 % and then at least 53 % again on fresh seeds (one
lucky set of seeds is no improvement). The result goes into
`tn_bot_roster` by hand (Expert), then **train** rates the roster again.

ctest `rating` checks the OpenSkill numbers against openskill's reference example, the book
file, the schedule, that a seed replays the same match, that Hard beats Beginner, and that the
roster's ratings are rated (100+ games each) and grow from Beginner to Expert.
