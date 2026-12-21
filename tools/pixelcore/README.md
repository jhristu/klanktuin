# Klanktuin arcade artwork

`arcade.js` is the Pixelcore source for ECHO's dial and HOOPS' court, ball and
three shooters. `maze.js` provides KNIKKERS' tabletop, wood grain, rail pieces,
markers, and glass marble. `picker.js` builds the shared SPEELTUIN and settings cabinet,
including five game miniatures and five settings icons, and the timed-break
marquee. Pixelcore computes lighting before export. The firmware draws
the baked art at 2× and handles game state, input, and animation.

The generated PNGs in `content/arcade_art/` are checked in, so building the
firmware needs no browser, Node, or Pixelcore installation. To regenerate them
with Node 22, Chrome, and the Pixelcore skill installed:

```sh
.venv/bin/python tools/pixelcore/export.py --skill ~/.agents/skills/pixelcore
```

Pass `--game knikkers` to regenerate the maze assets alone or `--game picker`
to regenerate the two cabinet screens together. Use `--game intro` to bake only
the timed-break marquee. Settings is packed as an overlay
over the game picker so the cabinet artwork is stored only once.

`tools/build_content.py` crops transparent borders and packs the plates as
indexed RGB565 images. ECHO's note and success variants store only the
pixels that change from the idle dial. KNIKKERS uses the same floor texture on
every generated board and clips it to the playable cells.
