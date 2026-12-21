Deliverable: game, illustrated in tools/springen.py and rendered in main/horse.cpp
Anchor: none

FRAME: 466×466 round watch, side view. Indexed 233×233 artwork at 2×,
including the horse, obstacles and picker. Horse anchor (64,170).
OPENING VIEW: endless ride with a random horse in Speeltuin. Weather cycles through
daylight, rain and sunset from a random start. Rain moves in two
layers behind the horse and turns hoof dust into spray.
INPUT: one tap jumps; the watch supplies the camera, frame rate and Dutch UI.
PLANES, SHAPES, FORMS, MATERIALS, LIGHT, MOTION:

| Plane | Shape | Form | Material | Light | Motion |
|---|---|---|---|---|---|
| Sky 0–51% | sun, clouds, snowcaps, pines | faceted | peach on violet | golden horizon | fixed |
| Pasture 52–64% | paddock fence | flat | wood rails | warm edges | half speed |
| Track 68–83% | rails, footing | flat | red enamel and sand | dark contact | full speed |
| Horse 10–48% x | haunches, neck, muzzle | jointed | chestnut, white socks | golden back | 12 stride and 3 jump poses, 84 px leap |
| Verge 80–100% | flowers | flat | deep teal, butter yellow | side light | full speed |

PALETTE: 256 landscape colours, darkest on hooves and mane, brightest on rails.
FORMAT: three coats, endless rides (224–680 px/s). Rotate rails, hay, logs and
water. QA: round crop, tucked legs, perfect stars and retry. Use the
firmware host renderer for captures.
