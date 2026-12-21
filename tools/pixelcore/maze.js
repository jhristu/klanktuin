// KNIKKERS is assembled from these lit materials by the native maze renderer.
import {
  buildPalette, formBevel, formFlat, formHeight, formRound, hexToLinear, paintSurface,
  patternOf, patternSum, rampFrom, shapeEllipse, shapeFn, shapeOp, shapePoly, shapeRect,
} from './engine/pixelcore.js';

const C = 116.5;
const felt = rampFrom([0x0b161b, 0x11272a, 0x1b3d3a, 0x2d564e, 0x557568], 11);
const maple = rampFrom([0x553821, 0x85633f, 0xb38850, 0xcda067, 0xedd0a0], 12);
const walnut = rampFrom([0x291e1a, 0x4c3021, 0x704526, 0x9b6b40, 0xc3945e], 10);
const brass = rampFrom([0x553c27, 0x8e693e, 0xc49655, 0xf0c675, 0xffe6aa], 10);
const emerald = rampFrom([0x102e28, 0x20533d, 0x36865c, 0x79c683, 0xd0e6ad], 10);
const marble = rampFrom([0x172b44, 0x284b69, 0x4e849b, 0x83bdc7, 0xc8e9df, 0xfff5df], 14);
const white = rampFrom([0x776a4b, 0xd0b890, 0xfff4d0], 7);
const ink = rampFrom([0x100e13, 0x211c20, 0x36302a], 6);

export const mazePalette = buildPalette({
  ramps: [felt, maple, walnut, brass, emerald, marble, white, ink],
  colors: [0x000000, 0x081014],
});

export const mazeEnv = {
  ambient: { near: [.30, .32, .36], far: [.43, .48, .46] },
  sun: { dir: [-.64, .77], intensity: .97, wrap: .65, color: hexToLinear(0xffe6c6) },
};

function paint(pb, shape, form, ramp, body, z, extra = {}) {
  paintSurface(pb, shape, form, { ramp, body, occ: 0, ...extra }, { z });
}

function bevel(pb, shape, width, ramp, body, z, extra) {
  paint(pb, shape, formBevel(shape, { width, tilt: .65 }), ramp, body, z, extra);
}

function circle(radius) {
  return shapeEllipse(C, C, radius, radius);
}

function ring(outer, inner) {
  return shapeOp(circle(outer), circle(inner), 'sub');
}

function backing(pb) {
  const casework = circle(116);
  bevel(pb, casework, 4, walnut, 4, .58);
  bevel(pb, ring(113, 109), 2, brass, 5, .54);
  const field = circle(109);
  const form = formHeight(formBevel(field, { width: 7 }), {
    height: (u, v) => -((u - C) ** 2 + (v - C) ** 2) / 400,
    gain: .6,
  });
  paint(pb, field, form, felt, 5, .52, {
    pattern: patternOf('weave', { cell: [5, 5], step: -.5, seed: 39 }),
  });
  bevel(pb, ring(103, 102), 1, felt, 6, .49);
  for (const [x, y] of [[116, 5], [5, 116], [227, 116], [116, 227]]) {
    bevel(pb, shapeEllipse(x + .5, y + .5, 2.5, 2.5), 1, brass, 7, .47);
  }
}

function floor(pb) {
  const board = shapeRect(34, 30, 165, 165);
  const wood = formHeight(formFlat(), {
    height: (u, v) => .45 * Math.sin(v / 3.5) + .18 * Math.sin((u + v) / 9),
  });
  paint(pb, board, wood, maple, 6, .54, {
    pattern: patternSum(
      patternOf('boards', { cell: [48, 9], along: 'u', seed: 58, jitter: .33 }),
      patternOf('streaks', { cell: [37, 5], along: 'u', seed: 109, amount: .55 }),
    ),
  });
}

function rail(pb, vertical, length) {
  const shape = shapeRect(16, 16, vertical ? 4 : length, vertical ? length : 4);
  bevel(pb, shape, 2, walnut, 5, .47, {
    pattern: patternOf('streaks', { cell: 4, along: vertical ? 'v' : 'u', seed: 33 }),
  });
}

function trap(pb, radius) {
  bevel(pb, circle(radius), 2, walnut, 2, .53);
  bevel(pb, ring(radius - 1, radius - 4), 2, brass, 6, .48);
  // The cut exposes the end grain before it falls into the dark pocket.
  bevel(pb, circle(radius - 3), 2, walnut, 1, .46);
  bevel(pb, circle(radius - 5), 2, ink, 0, .43);
}

function goal(pb) {
  bevel(pb, shapeRect(109, 106, 2, 22), 1, brass, 6, .46);
  bevel(pb, shapeEllipse(110, 106, 2, 2), 1, brass, 8, .41);
  const banner = shapePoly([[111, 108], [127, 108], [125, 117], [111, 117]]);
  const waved = formHeight(formFlat(), { height: u => Math.sin((u - 110) * .55) * 1.2 });
  const checks = shapeFn(111, 108, 16, 9,
    (x, y) => (Math.floor((x - 111) / 4) + Math.floor((y - 108) / 3)) % 2);
  paint(pb, banner, waved, white, 5, .42);
  paint(pb, shapeOp(banner, checks, 'and'), waved, ink, 5, .39);
}

function glassBall(pb, radius) {
  const dia = 2 * radius;
  const form = formRound({ of: 'sphere', box: [C - radius, C - radius, dia, dia],
    light: [-.64, -.77], bands: radius < 4 ? 3 : 5 });
  paint(pb, circle(radius), form, marble, 6, .42, {
    // A colored ribbon through the glass bends with the sphere's surface.
    pattern: ({ x, y }) => Math.abs((x - C) + .7 * (y - C) + .08 * (y - C) ** 2) < radius * .32 ? -2 : 0,
    light: { gloss: .45, receive: .85 },
  });
  if (radius >= 4) {
    const glint = shapeEllipse(C - radius * .37, C - radius * .36, 1.5, 1);
    paint(pb, glint, form, white, 6, .37, { emis: 26 });
  }
}

export function paintMaze(plate, pb) {
  const [, piece, option] = plate.split('-');
  switch (piece) {
    case 'back': backing(pb); break;
    case 'floor': floor(pb); break;
    case 'row': rail(pb, false, Number(option)); break;
    case 'column': rail(pb, true, Number(option)); break;
    case 'trap': trap(pb, Number(option)); break;
    case 'start': {
      const r = Number(option);
      bevel(pb, ring(r, r - 2), 1, emerald, 6, .47);
      break;
    }
    case 'goal': goal(pb); break;
    case 'marble': glassBall(pb, Number(option)); break;
  }
}
