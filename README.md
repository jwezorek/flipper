# flipper

Flipper is a hex-grid puzzle game. Match the target pattern in the upper left by clicking a stamp on the right, then clicking a board hex to center the stamp there.

## How colors combine

Each colored hex on a stamp combines with the hex beneath it using XOR (exclusive OR). Think of each color as two bits. A `1` in the stamp flips the matching board bit, and a `0` leaves it alone.

For example, stamping yellow (`10`) onto pink (`01`) makes green (`11`). Stamp yellow there again and the hex turns pink again. Two matching colors cancel out to empty (`00`), so stamping the same pattern twice in the same spot restores the original board.

Board holes stay open when stamped. A wall blocks the whole stamp unless it lines up with a hole in the stamp. All seven stamp positions need clearance, including blank ones. Hover before clicking to see which hexes would change. Corner marks show blank stamp cells, and an × identifies each wall that blocks the move. A blocked click costs no moves.

## Controls

In play mode, press **D** to show or hide stamp labels and the axial coordinates on every playable hex.

Each stamp application uses one move. The play counter shows moves used and the level's limit. Press **Ctrl+Z** to undo the last application and recover its move, even after reaching the limit.

Press **E** to enter edit mode and change **Max moves** for the current level. Choose **Unlimited** to remove the limit. Older level files without a `max_moves` field also use unlimited play.

In the editor, click a hex to cycle through pink, yellow, green, and hole. The next click turns a board hole into a wall or a stamp hole back to blank. Clicking a wall restores a blank cell. Editing terrain on either board updates the other board at the same position.

Level JSON uses `"color": 0`, `1`, or `2` for the three colors. A terrain entry uses the same `q` and `r` coordinates with `"terrain": "hole"` or `"terrain": "wall"`. Board terrain can be declared on either the initial board or the target. If both specify a cell with terrain, their entries must agree. Omitted stamp cells are blank.
