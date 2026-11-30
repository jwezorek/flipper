# flipper

Flipper is a hex-grid puzzle game. Match the target pattern in the upper left by clicking a stamp on the right, then clicking a board hex to center the stamp there.

## How colors combine

Each colored hex on a stamp combines with the hex beneath it using XOR (exclusive OR). Think of each color as two bits. A `1` in the stamp flips the matching board bit, and a `0` leaves it alone.

For example, stamping yellow (`10`) onto pink (`01`) makes green (`11`). Stamp yellow there again and the hex turns pink again. Two matching colors cancel out to empty (`00`), so stamping the same pattern twice in the same spot restores the original board.

## Controls

In play mode, press **D** to show or hide stamp labels and the axial coordinates on every playable hex.

Each stamp application uses one move. The play counter shows moves used and the level's limit. Press **Ctrl+Z** to undo the last application and recover its move, even after reaching the limit.

Press **E** to enter edit mode and change **Max moves** for the current level. Choose **Unlimited** to remove the limit. Older level files without a `max_moves` field also use unlimited play.
