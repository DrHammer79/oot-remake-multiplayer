# Extra enemy files

Multiplayer-only moves for the game's own enemies, read by the randomizer's builder (`--extra-behaviors`). They only add
to an enemy: with one player in the fight it plays as it does without them.

SPDX-License-Identifier: GPL-3.0-or-later. That is the licence of every file in this folder (JSON has no comments, so it
is said here).

## Files

| File | What it is |
|---|---|
| `NNN-<enemy>.json` | one enemy's added moves, read in number order (`001-gohma.json`); each number once |
| `cards/*.json` | optional: cards of our own, each one a list of the builder's cards |
| `fight_cards.json` | optional: more node cards for the builder |
| `multiplayer.schema.json` | the shape of one `multiplayer` entry |

An enemy file:

```json
{
  "format": 2,
  "enemy": "Enemy_DungeonBoss_Gohma",
  "base": "Enemy_DungeonBoss_Gohma",
  "changes": [],
  "multiplayer": [
    { "op": "behavior", "id": "gohma_gate", "card": "gamedata_int_gte",
      "values": { "flag": "Squadala_FightPlayerCount", "value": 2, "command": "BasicAttack",
                  "when_true": "SpecialAttack01", "when_false": "" } }
  ]
}
```

- `enemy` and `base` are the same name for one of the game's enemies; a copied enemy (`Enemy_C_...`) names another base.
- `changes` is there and empty (the builder wants the key), and there is no `enhanced`: those change the enemy for one
  player too.
- Each file has a `gamedata_int_gte` card on `Squadala_FightPlayerCount` with `value` 2 or more. The game sets that number
  to the players in the fight, 1 when alone. Below `value` the enemy does `when_false`: write it as `""`, which keeps the
  action as it was. Left out, the builder takes `Wait`, and with one player the enemy would stand still instead.
- An `attack_chain` changes its `trigger` for one player too, and a gate on that same action does not undo it. So the
  trigger is an action the enemy never picks by itself, the chain comes first, and the gate names it as `when_true`.
- Ids are used once per file. A game data flag we name starts with `Squadala_`.

## Check

`python tools/rando/check_enemies_extra.py` says OK, or names each file and what is wrong with it. CI runs it on every push.
It needs no game files, so it cannot say that the builder takes a move.

## In the kit

The kit carries this folder. It is given to the randomizer only when `tools/release/kit/hookshot/OOTRR.txt` says
`extra_behaviors=1`, which waits for a release that knows the option.
