// The watch draws the Dutch labels above this baked cabinet.
import {
  buildPalette, formBevel, formFlat, formRidged, formRound, hexToLinear, paintSurface,
  patternOf, rampFrom, shapeEllipse, shapeOp, shapePoly, shapeRect,
} from './engine/pixelcore.js';

// Cabinet colors come from the Klanktuin menu: burgundy, red, orange and gold.
const casing = rampFrom([0x18080c, 0x2e1218, 0x532326, 0x8c423c, 0xb66049], 14);
const enamel = rampFrom([0x210b10, 0x39161b, 0x532326, 0x782d30, 0xc84448], 14);
const brass = rampFrom([0x472019, 0x8c411f, 0xd76821, 0xf67e28, 0xf5bc30, 0xfff0be], 15);
const slate = rampFrom([0x090f1c, 0x18263a, 0x344961, 0x648395, 0xa2bec2], 14);
const glass = rampFrom([0x12313e, 0x215469, 0x428da1, 0x81d0cb, 0xcdf9db], 12);
const jade = rampFrom([0x193b32, 0x2f7152, 0x62b77d, 0xbcf0ab], 9);
const coral = rampFrom([0x462333, 0x872f43, 0xd55858, 0xffaa83], 10);
const iris = rampFrom([0x252c54, 0x3b5281, 0x678ccd, 0xb5c9f9], 9);
const ochre = rampFrom([0x642e32, 0xaa5234, 0xe58b47, 0xffd285], 11);
const linen = rampFrom([0x6d6470, 0xaaa19c, 0xe9d5b6, 0xffedcd], 8);

export const pickerPalette = buildPalette({
  ramps: [casing, enamel, brass, slate, glass, jade, coral, iris, ochre, linen],
  colors: [0x000000],
});

export const pickerEnv = {
  ambient: { near: [.34, .29, .29], far: [.37, .31, .31] },
  sun: { dir: [-.64, .77], intensity: 1.15, wrap: .63, color: hexToLinear(0xffebce) },
};

function face(pb, shape, ramp, body, z, width = 2, material = {}) {
  paintSurface(pb, shape, width ? formBevel(shape, { width, tilt: .65 }) : formFlat(),
    { ramp, body, occ: 0, ...material }, { z });
}

function panel(pb, x, y, w, h, cut, ramp, body, z, width = 2) {
  face(pb, shapePoly([
    [x + cut, y], [x + w - cut, y], [x + w, y + cut], [x + w, y + h - cut],
    [x + w - cut, y + h], [x + cut, y + h], [x, y + h - cut], [x, y + cut],
  ]), ramp, body, z, width);
}

function tile(pb, x, y, w, h, ramp, body, z, width = 0) {
  face(pb, shapeRect(x, y, w, h), ramp, body, z, width);
}

function sphere(pb, x, y, radius, ramp, body, pattern) {
  paintSurface(pb, shapeEllipse(x, y, radius, radius), formRound({
    of: 'sphere', box: [x - radius, y - radius, radius * 2, radius * 2], bands: 6,
  }), { ramp, body, pattern, occ: 0, light: { gloss: ramp === glass ? .65 : .16 } }, { z: .39 });
}

function marble(pb, y) {
  sphere(pb, 59, y, 8, glass, 6, ({ u, v }) => {
    const ribbon = Math.abs(u - 9 + .55 * (v - 7) + .10 * (v - 7) ** 2);
    return ribbon < 1.7 ? 3 : ribbon < 3.2 ? -2 : 0;
  });
  tile(pb, 55, y - 5, 3, 2, linen, 6, .37);
}

function echo(pb, y) {
  const pads = [
    [56, y - 5, jade, 6], [64, y - 5, coral, 7],
    [56, y + 3, iris, 6], [64, y + 3, brass, 8],
  ];
  for (const [x, cy, ramp, body] of pads)
    face(pb, shapeEllipse(x, cy, 3.5, 3.5), ramp, body, .39, 2);
}

function hoops(pb, y) {
  sphere(pb, 59, y, 8, ochre, 7, ({ u, v }) => {
    const x = u - 8, dy = v - 8;
    return Math.abs(dy + .48 * x) < .8 || Math.abs(x - .32 * dy + .10 * dy ** 2) < .72 ? -5 : 0;
  });
}

function flappy(pb, y) {
  const wing = shapePoly([[49, y - 1], [51, y - 4], [57, y - 3], [59, y + 2], [52, y + 3]]);
  const body = shapePoly([[52, y - 2], [55, y - 6], [62, y - 7], [66, y - 4],
    [66, y + 3], [63, y + 6], [56, y + 6], [52, y + 3]]);
  tile(pb, 49, y + 6, 20, 2, glass, 4, .45);
  face(pb, body, brass, 10, .41, 2);
  face(pb, wing, ochre, 7, .39, 1);
  tile(pb, 65, y, 5, 3, coral, 8, .39, 1);
  tile(pb, 61, y - 4, 3, 4, linen, 6, .39);
  tile(pb, 63, y - 3, 1, 3, slate, 0, .37);
}

function race(pb, y) {
  tile(pb, 49, y + 5, 21, 3, slate, 3, .45);
  face(pb, shapePoly([[49, y + 1], [51, y - 2], [54, y - 2], [58, y - 6],
    [63, y - 6], [66, y - 2], [69, y - 1], [70, y + 4], [49, y + 4]]), coral, 7, .41, 2);
  face(pb, shapePoly([[56, y - 2], [59, y - 5], [62, y - 5], [65, y - 2]]), glass, 7, .39, 1);
  tile(pb, 67, y, 3, 2, linen, 6, .39);
  for (const x of [54, 65]) {
    face(pb, shapeEllipse(x, y + 4, 3, 3), slate, 1, .37, 1);
    tile(pb, x - 1, y + 3, 2, 2, linen, 3, .35);
  }
}

const icons = [marble, echo, hoops, flappy, race];
const slot = { x: 43, y: 46, w: 147, h: 25, pitch: 30 };
const settingsSlot = { x: 50, y: 58, w: 132, h: 21, pitch: 24 };

function settingMark(pb, x, y, points, tone = 12) {
  face(pb, shapePoly(points.map(([dx, dy]) => [x + dx, y + dy])), brass, tone, .42, 1);
}

function volume(pb, y) {
  settingMark(pb, 62, y, [[-7, -3], [-3, -3], [2, -7], [2, 7], [-3, 3], [-7, 3]]);
  settingMark(pb, 62, y, [[4, -5], [6, -5], [8, -2], [8, 2], [6, 5], [4, 5],
    [6, 1], [6, -1]], 10);
}

function brightness(pb, y) {
  face(pb, shapeEllipse(62, y, 4, 4), brass, 13, .42, 1);
  for (const [dx, dy] of [[-7, 0], [7, 0], [0, -7], [0, 7], [-5, -5], [5, -5], [-5, 5], [5, 5]])
    tile(pb, 61 + dx, y - 1 + dy, 2, 2, brass, 11, .42);
}

function restart(pb, y) {
  settingMark(pb, 62, y, [[-8, -1], [-3, -7], [-3, -4], [4, -4], [7, -1], [7, 4],
    [4, 7], [-4, 7], [-4, 4], [3, 4], [4, 3], [4, 0], [3, -1], [-3, -1], [-3, 3]]);
}

function sleep(pb, y) {
  const crescent = shapeOp(shapeEllipse(62, y, 7, 7), shapeEllipse(66, y - 4, 6, 6), 'sub');
  face(pb, crescent, brass, 12, .42, 2);
}

function resume(pb, y) {
  settingMark(pb, 62, y, [[-4, -7], [7, 0], [-4, 7]]);
}

const settingsIcons = [volume, brightness, restart, sleep, resume];

export function pickerBoxes(settings) {
  const layout = settings ? settingsSlot : slot;
  return (settings ? settingsIcons : icons).map((icon, i) => ({
    name: icon.name, x: layout.x, y: layout.y + i * layout.pitch,
    w: layout.w, h: layout.h, state: 'idle',
  }));
}

function cabinetShell(far, fixtures) {
  face(far, shapeEllipse(116.5, 116.5, 117, 117), casing, 6, .81, 5);
  face(far, shapeEllipse(116.5, 116.5, 111.5, 111.5), casing, 2, .79, 3);
  const enamelFace = shapeEllipse(116.5, 116.5, 108.5, 108.5);
  paintSurface(fixtures, enamelFace, formRidged(formFlat(), { along: 'u', period: 9, depth: .24 }),
    { ramp: enamel, body: 4, pattern: patternOf('streaks', {
      along: 'v', cell: [7, 42], seed: 53, step: 0, relief: 1,
    }), occ: 0 }, { z: .66 });
}

export function paintBreakIntro({ far, fixtures, play }) {
  cabinetShell(far, fixtures);
  panel(fixtures, 10, 72, 213, 91, 13, casing, 9, .62, 4);
  panel(fixtures, 14, 76, 205, 83, 11, brass, 9, .61, 3);
  panel(play, 18, 80, 197, 75, 9, casing, 1, .52, 4);
  panel(play, 23, 85, 187, 65, 6, slate, 0, .51);

  // An amber START button and its raised play symbol crown the marquee.
  face(play, shapeEllipse(116, 50, 25, 24), casing, 2, .54, 4);
  face(play, shapeEllipse(116, 49, 21, 21), brass, 11, .52, 3);
  face(play, shapeEllipse(116, 48, 17, 17), ochre, 7, .50, 4);
  face(play, shapePoly([[111, 39], [124, 48], [111, 57]]), brass, 14, .48, 2,
    { light: { gloss: .2 } });

  // Mirrored bursts follow the panel's own pixel grid.
  for (const [x, y, ramp, body] of [
    [61, 47, brass, 13], [172, 47, brass, 13],
    [83, 32, glass, 9], [150, 32, coral, 9],
    [78, 64, coral, 9], [155, 64, glass, 9],
  ]) {
    face(play, shapePoly([[x, y - 5], [x + 2, y - 2], [x + 5, y],
      [x + 2, y + 2], [x, y + 5], [x - 2, y + 2], [x - 5, y], [x - 2, y - 2]]),
    ramp, body, .50, 1);
  }
  panel(play, 73, 171, 87, 22, 7, casing, 1, .54, 3);
  for (const [x, ramp] of [[86, jade], [101, coral], [116, iris], [131, brass], [146, glass]])
    face(play, shapeEllipse(x, 182, 4, 4), ramp, 7, .49, 2);
}

export function paintPicker({ far, fixtures, play }, settings) {
  cabinetShell(far, fixtures);
  panel(fixtures, 37, 41, 159, 150, 8, casing, 1, .62);
  for (const x of [31, 198]) {
    panel(fixtures, x, 67, 4, 91, 2, casing, 1, .62, 1);
    tile(fixtures, x + 1, 78, 2, 69, brass, 8, .60);
    for (const y of [65, 159]) face(fixtures, shapeEllipse(x + 2, y + 1, 3, 3), brass, 12, .59, 1);
  }

  panel(play, 51, 15, 131, 25, 6, brass, 12, .56, 2);
  panel(play, 54, 17, 125, 21, 4, casing, 1, .54, 2);
  for (const x of [55, 176]) tile(play, x, 27, 2, 2, brass, 12, .51);

  const layout = settings ? settingsSlot : slot;
  for (const [i, icon] of (settings ? settingsIcons : icons).entries()) {
    const { x, w, h } = layout;
    const y = layout.y + i * layout.pitch;
    const mid = y + Math.floor(h / 2);
    panel(play, x, y, w, h, 5, casing, 10, .56, 2);
    panel(play, x + 1, y + 2, w - 2, h - 4, 4, enamel, 6, .53, 2);
    panel(play, x + (settings ? 2 : 4), y + 3, settings ? 21 : 25, h - 6, 3, casing, 1, .49, 2);
    icon(play, mid);
    if (settings && i < 2) {
      for (let x = 145; x <= 165; x += 10)
        panel(play, x, mid - 3, 8, 6, 1, casing, 1, .49, 1);
    } else {
      const tip = x + w - 6;
      face(play, shapePoly([[tip - 3, mid - 5], [tip + 2, mid], [tip - 3, mid + 5],
        [tip - 3, mid + 2], [tip - 1, mid], [tip - 3, mid - 2]]), brass, 12, .49, 0);
    }
  }

  if (settings) panel(play, 86, 43, 61, 13, 3, casing, 1, .55, 2);
  else panel(play, 70, 200, 93, 16, 5, casing, 1, .55, 2);
  for (const x of [85, 100, 115, 130, 145]) tile(fixtures, x, 221, 3, 2, brass, 8, .61);
}
