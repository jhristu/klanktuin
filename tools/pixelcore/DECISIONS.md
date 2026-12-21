Deliverable: game artwork baked offline for Klanktuin's native arcade
Anchor: none

FRAME: 233×233 art pixels at exactly 2× on the 466×466 round display. Locked
camera. The ball is 15 art pixels across (6.4%); Echo's small marks are at
least 2 pixels thick and label the much larger touch targets.

OPENING VIEW: HOOPS opens on a night gym with the shooter at the end of the
aim track. ECHO opens with all four pads off and its round counter in the hub.
KNIKKERS opens on a carved tabletop labyrinth, with the marble on its green
start ring and a checkered pennant marking the goal.
INPUT: The existing firmware sets the controls, touch regions, ball, rim and
shooter positions, playable area, and Dutch text. The artwork is original.

PLANES / SHAPES / FORMS / MATERIALS / LIGHT / MOTION:
- HOOPS far (z .81): indigo brick above y .48; staggered courses in blue
  shadow. Three banks of high gym windows, one warm and two cool.
- HOOPS middle (.65): acoustic panelling, wall rails, and a mounted glass
  backboard at x .34–.66, y .21–.39. Ridged wood panelling, bevelled metal
  frame, and reflected diagonal stripes in the glass. Static.
- HOOPS play (.53): maple boards below y .48, projected toward the floor's
  vanishing point; green painted lane and cream free-throw markings. Light
  from warm upper left; muted blue fill. Static floor and markings.
- HOOPS foreground (.40): rust-orange leather ball with rounded normals,
  dark curved seams, and warm highlights. Dark blue jersey with woven trim,
  three skin/hair ramps and animated arms. Native tick owns aim, charge,
  release, flight, bounce, net sway and score; use whole art pixels for assets.
- ECHO enclosure (.79): charcoal metal ring, recessed black channel, inset
  dim fasteners and radial scoring around the pad gaps. Chamfered steel under
  cool upper-left key and low neutral fill. Static.
- ECHO play (.56): four glazed wedges spanning radius 45–112 art pixels.
  Bevels, inset rubber sides, and four raised symbols. Green, red, blue,
  amber clockwise, as on the original. Each active surface emits its own
  light; spill is confined to its recess so other input targets stay quiet.
- ECHO foreground (.46): concentric bevelled hub (radius 38) with dark face.
  Brass rim on a completed round. Native tick owns the discrete note pulses,
  text and retry state.
- KNIKKERS far (.81): green baize and brass trim at radius 106–114, with a
  recessed inner band. Grazing warm upper-left light and cool green shadows.
- KNIKKERS play (.55): continuous horizontal maple boards across the
  generated cell mask (roughly x .16–.84, y .14–.83); joints, grain, and a
  low soft key. Dark walnut rails (4 art px wide, boxed bevels) follow the
  collision walls exactly. Recessed brass trap holes, a green start ring,
  and a checkered pennant distinguish the three kinds of marked cell.
- KNIKKERS foreground (.38): a cool glass marble, 10 or 14 art px across on
  the two grid sizes; rounded form and a luminous ribbon of glass. Native
  motion drives rolling, contact, shrinking into a hole, and the win flash.

PALETTE: dark indigo through cool slate for steel/glass; burgundy through
burnt ochre and cream for the maple and light; deep teal through sage for the
lane; four independently shaded pad ramps. Up to 128 colors per baked plate
including the transparent key, then packed to RGB565.
FORMAT: procedural Pixelcore source and generated PNG plates; no web runtime
on the watch, no gameplay changes. QA: panel edge, dial gaps, active pad
isolation, backboard/rim alignment, ball/contact, and charge meter legibility.

## SPEELTUIN picker

- Frame: 233×233 at 2×, locked front view; each game's miniature occupies a
  21×19 art-pixel window. Keep the existing five 147×25 tap targets at a
  30-pixel pitch and their existing order.
- Planes: stepped circular burgundy bezel (.81), ridged red enamel cabinet
  (.65), inset marquee and five bevelled cartridge slots (.53), and the title,
  game labels and Dutch tap prompt composed natively above the art.
- Shapes and forms: an octagonal brass marquee, etched cabinet rails, five
  shallow chamfered cartridges with recessed left wells, and a stepped vent
  beneath the labels. The wells show a glass marble, four ECHO pads, a
  leather basketball, a bird in a canal-blue sky and a red racing car.
- Materials and light: borrow the Klanktuin main menu's burgundy shadows and
  red faces, with its orange and yellow on the marquee, rails and arrows.
  Upper-left cream key and warm ambient fill. Keep the games' own icon
  colors and the label faces quiet. Static, with no parallax.
- Format: one opaque baked plate under native text. QA at 1× and 2×:
  marquee, label contrast, longest game name, five icon silhouettes,
  alignment with the tap targets, and clipping at the circular edge.

## Klanktuin settings

- Share the game picker's 233×233 cabinet, marquee, side rails and lighting.
  Keep the existing 48-screen-pixel row pitch and tap bands. The settings
  insert has five 132×21 art-pixel slots and a narrow battery recess above them.
- Five gold and copper icons identify volume, brightness, restart, sleep and
  resume. The first two controls have three recessed level lights each; the
  firmware fills them from the current settings and draws the battery and text.
- Export only the pixels that differ from the picker. Check label and icon
  legibility at 2×, all three level wells, the battery recess, and the blank
  footer reserved for the existing gesture.

## Timed-break marquee

- Frame: the same 233×233 front view at 2×. The round enamel shell and burgundy
  bezel stay in shadow behind a brass marquee, 213×91 art pixels, centered
  below a 42-pixel amber play button.
- Shapes and forms: stepped bevels on the button and marquee, a dark slate
  label recess, six inset bursts, and five colored pilot lamps. Reserve the
  central 187×65 art pixels for two lines of native 5×7 lettering.
- Light and materials: the picker's warm upper-left key and ridged enamel;
  a soft amber light above the button brightens the brass lip without
  tinting the title well. The shared cabinet palette packs to RGB565.
- Motion and format: one baked plate. Firmware fades it and the title up
  together over 300 ms, then hands off to the game after three seconds.
  Check round-edge clipping, title contrast, and the play-button silhouette.
