// Pixelcore authoring source. The watch renders the exported plates and its native HUD.
import {
  bakeScene, buildPalette, createApp, formBevel, formFlat, formHeight, formPlane,
  formRidged, formRound, hexToLinear, paintSurface, patternOf, patternSum, rampFrom,
  registerPalette, setFrame, shapeEllipse, shapeFn, shapeOp, shapePoly, shapeRect,
  withUrlEnv,
} from './engine/pixelcore.js';
import { mazeEnv, mazePalette, paintMaze } from './maze.js';
import { paintBreakIntro, paintPicker, pickerBoxes, pickerEnv, pickerPalette } from './picker.js';

const W = 233, H = 233, C = 116.5;
setFrame(W, H);
const params = new URLSearchParams(location.search);
const plate = params.get('plate') ?? 'court';
const maze = plate.startsWith('maze-');
const echo = plate.startsWith('echo');
const settings = plate === 'settings';
const picker = plate === 'picker' || settings;
const breakIntro = plate === 'break-intro';
const active = ['echo-green', 'echo-red', 'echo-blue', 'echo-amber'].indexOf(plate);
const padCenters = [[116, 38], [194, 116], [116, 194], [38, 116]];
const ink = 0x020407;

const steel = rampFrom([0x0d1521, 0x192735, 0x354956, 0x586c77, 0x93aeb3], 8);
const brass = rampFrom([0x553624, 0x9f6134, 0xdca655, 0xf4cb79, 0xffe6aa], 8);
const brick = rampFrom([0x1b1b2b, 0x322737, 0x473342, 0x604546, 0x806059], 8);
const glass = rampFrom([0x142932, 0x224650, 0x43656f, 0x7d9da0, 0xc3cfbb], 8);
const linen = rampFrom([0x68595a, 0x9f8678, 0xc6ab88, 0xffe5b7], 8);
const wood = rampFrom([0x3e231d, 0x78442b, 0xa96436, 0xcd8c51, 0xf4bd76], 10);
const lane = rampFrom([0x0e2b30, 0x194441, 0x2d6355, 0x508373, 0x8db5a1], 9);
const leather = rampFrom([0x57251b, 0x8f3c21, 0xc66025, 0xec8c42, 0xffcc79], 9);
const jersey = rampFrom([0x0c1a2a, 0x163446, 0x245564, 0x357683, 0x9bd1bd], 8);
const players = [
  [[0x301b1a, 0x70412f, 0xb07650], [0x100c16, 0x251c20, 0x4d3025]],
  [[0x5e3830, 0xbc805a, 0xf4c891], [0x101421, 0x272333, 0x514041]],
  [[0x865447, 0xe7af89, 0xffdfb1], [0x38212a, 0x83533b, 0xbf8556]],
];
const pads = [
  [0x0d241e, 0x194f36, 0x2b965e, 0x56de89, 0xb3ffd3],
  [0x2a1322, 0x672437, 0xb43b4d, 0xfb686f, 0xffb0a5],
  [0x0d1d39, 0x1d4374, 0x386fb9, 0x65aaff, 0xb5e0ff],
  [0x2a1e1b, 0x644a20, 0xad772b, 0xf5bd48, 0xffeb9c],
].map(colors => rampFrom(colors, 11));

// Each material's ramp spans its shaded face, reflected fill and lit edge.
const ramps = echo ? [steel, brass, ...pads] :
  [steel, brass, brick, glass, linen, wood, lane, leather, jersey,
    ...players.flat().map(colors => rampFrom(colors, 6))];
registerPalette('arcade', picker || breakIntro ? pickerPalette : maze ? mazePalette :
  buildPalette({ ramps, colors: [0x000000, ink, 0x0a1019, 0xfbf0d4] }));

const env = withUrlEnv({
  palette: 'arcade',
  ambient: { near: [0.26, 0.28, 0.32], far: [0.34, 0.36, 0.40] },
  sun: { dir: [-0.62, 0.78], intensity: 1.05, wrap: .65,
    color: hexToLinear(echo ? 0xdfebff : 0xffe1b8) },
  sky: { top: [0, 0, 0], bottom: [0, 0, 0] },
  fog: { start: .83, near: [0, 0, 0], far: [0.03, 0.035, 0.06] },
  grade: { dither: 0 },
  bloom: { halo: 0, strength: 0 },
  lights: { dither: 0, wobble: 0 },
  litClamp: 1.05,
  ...(maze ? mazeEnv : {}),
  ...(picker || breakIntro ? pickerEnv : {}),
});

function surface(pb, shape, form, ramp, body, z, extra = {}) {
  paintSurface(pb, shape, form, { ramp, body, occ: 0, ...extra }, { z });
}

function inset(pb, shape, ramp, body, z, width = 2, extra) {
  surface(pb, shape, formBevel(shape, { width, tilt: .65 }), ramp, body, z, extra);
}

function rect(pb, x, y, w, h, ramp, body, z, width = 2, extra) {
  inset(pb, shapeRect(x, y, w, h), ramp, body, z, width, extra);
}

// A projected surface shared by the timber, painted key, and court lines.
const floorForm = formPlane({ origin: [C, 111], horizon: 58, pitch: 55 });
const boards = patternOf('boards', { cell: [10, 58], along: 'v', jitter: .33, seed: 53 });
const mapleGrain = patternSum(boards, patternOf('streaks', {
  cell: [6, 40], along: 'v', amount: .55, seed: 28,
}));
function court({ far, fixtures, play }) {
  const wall = shapeRect(0, 0, W, 111);
  surface(far, wall, formRidged(formFlat(), { along: 'v', period: 10, depth: .24 }),
    brick, 4, .81, { pattern: patternOf('courses', { cell: [26, 10], seed: 9, jitter: .2 }) });

  for (const [x, y, count, warm] of [[22, 36, 3, true], [92, 0, 4, false], [174, 36, 3, false]]) {
    const height = y === 0 ? 17 : 30;
    rect(fixtures, x - 3, y - 3, count * 13 + 5, height + 6, steel, 3, .67);
    for (let i = 0; i < count; ++i) {
      const left = x + i * 13;
      rect(fixtures, left, y, 11, height, warm ? brass : glass, 4, .65, 2);
      rect(fixtures, left, y + height - 11, 11, 2, steel, 3, .63, 1);
      inset(fixtures, shapePoly([[left + 1, y + 7], [left + 6, y + 2], [left + 8, y + 2],
        [left + 1, y + 11]]), warm ? brass : glass, 5, .62, 1);
    }
    rect(fixtures, x - 5, y + height + 2, count * 13 + 9, 3, linen, 2, .62, 1);
  }
  const wainscot = shapeRect(0, 86, W, 25);
  surface(fixtures, wainscot, formRidged(formFlat(), { along: 'u', period: 9, depth: .27 }),
    brick, 3, .67, { pattern: patternOf('boards', { cell: [9, 45], along: 'v', seed: 15 }) });
  rect(fixtures, 0, 84, W, 4, steel, 4, .64, 1);
  rect(fixtures, 0, 107, W, 4, wood, 3, .63, 1);

  surface(play, shapeRect(0, 111, W, H - 111), floorForm, wood, 4, .55, {
    pattern: mapleGrain, light: { gloss: .2 },
  });
  const key = shapeOp(shapeEllipse(C, 165, 56, 32),
    shapePoly([[76, 112], [157, 112], [173, 165], [60, 165]]), 'or');
  surface(play, key, floorForm, linen, 4, .53);
  surface(play, shapeOp(shapeEllipse(C, 165, 54, 30),
    shapePoly([[77, 113], [156, 113], [171, 165], [62, 165]]), 'or'),
    floorForm, lane, 4, .51, { pattern: boards });
  surface(play, shapeRect(61, 164, 111, 2), floorForm, linen, 4, .48);
  surface(play, shapeRect(0, 111, W, 2), floorForm, linen, 3, .48);
  const outerArc = shapeOp(shapeEllipse(C, 131, 117, 83), shapeEllipse(C, 131, 115, 81), 'sub');
  surface(play, shapeOp(outerArc, shapeRect(0, 111, W, 122), 'and'), floorForm, linen, 4, .47);

  rect(play, 110, 30, 13, 69, steel, 4, .48, 3);
  rect(play, 79, 47, 76, 45, steel, 4, .45, 3);
  rect(play, 81, 48, 72, 42, linen, 6, .43, 2);
  rect(play, 84, 51, 66, 36, glass, 4, .41, 2);
  for (const [x, width] of [[88, 6], [99, 2], [119, 3]]) {
    surface(play, shapePoly([[x + 14, 53], [x + 14 + width, 53], [x + width, 85], [x, 85]]),
      formPlane({ yaw: 16 }), glass, 5, .40);
  }
  const target = shapeOp(shapeRect(104, 65, 25, 22), shapeRect(106, 67, 21, 20), 'sub');
  inset(play, target, linen, 6, .37, 1);
  for (const x of [85, 147]) rect(play, x, 52, 2, 2, steel, 6, .37, 1);
}

function dial({ far, fixtures, play }) {
  inset(far, shapeEllipse(C, C, 116, 116), steel, 2, .81, 4);
  inset(fixtures, shapeEllipse(C, C, 114, 114), steel, 4, .67, 2);
  inset(fixtures, shapeEllipse(C, C, 112, 112), steel, 0, .64, 2);
  inset(play, shapeEllipse(C, C, 42, 42), steel, 1, .53, 3);
  const good = plate === 'echo-good';
  inset(play, shapeEllipse(C, C, 38, 38), good ? brass : steel, good ? 5 : 4, .49, 3,
    good ? { emis: 28 } : {});
  inset(play, shapeEllipse(C, C, 35, 35), steel, 1, .45, 2);

  for (let p = 0; p < 4; ++p) {
    // Measure against the firmware's half-pixel origin, radii, and diagonal gap.
    const wedge = shapeFn(0, 0, W, H, (x, y) => {
      const dx = 4 * x - 464, dy = 4 * y - 464;
      const ax = Math.abs(dx), ay = Math.abs(dy), r = dx * dx + dy * dy;
      const direction = ay > ax ? (dy < 0 ? 0 : 2) : (dx > 0 ? 1 : 3);
      return direction === p && r >= 180 ** 2 && r <= 450 ** 2 && Math.abs(ax - ay) >= 18;
    });
    const lit = p === active;
    const face = formHeight(formBevel(wedge, { width: 7, profile: 'round', tilt: .72 }), {
      height: (u, v) => -((u - C) ** 2 + (v - C) ** 2) / 170,
      gain: .52,
    });
    surface(play, wedge, face, pads[p], lit ? 4 : 2, .56, { emis: lit ? 96 : 0 });
    const [x, y] = padCenters[p];
    const symbols = [
      shapeOp(shapePoly([[x, y - 8], [x + 9, y + 8], [x - 9, y + 8]]),
        shapePoly([[x, y - 2], [x + 4, y + 5], [x - 4, y + 5]]), 'sub'),
      shapeOp(shapeRect(x - 6, y - 7, 4, 14), shapeRect(x + 2, y - 7, 4, 14), 'or'),
      shapeOp(shapeRect(x - 7, y - 7, 15, 15), shapeRect(x - 4, y - 4, 9, 9), 'sub'),
      shapeOp(shapePoly([[x, y - 9], [x + 9, y], [x, y + 9], [x - 9, y]]),
        shapePoly([[x, y - 4], [x + 4, y], [x, y + 4], [x - 4, y]]), 'sub'),
    ];
    inset(play, symbols[p], pads[p], lit ? 8 : 4, .51, 1, lit ? { emis: 112 } : {});
  }
  for (const [x, y] of [[55, 55], [178, 55], [55, 178], [178, 178]]) {
    inset(play, shapeEllipse(x, y, 3, 3), steel, 4, .52, 1);
    rect(play, x - 1, y, 3, 1, steel, 1, .49, 1);
  }
}

function basketball({ play }) {
  const ball = shapeEllipse(116.5, 116.5, 7.5, 7.5);
  const round = formRound({ of: 'sphere', box: [109, 109, 15, 15], bands: 5, light: [-.6, -.8] });
  surface(play, ball, round, leather, 5, .42, {
    pattern: ({ u, v }) => {
      const x = u - 7, y = v - 7;
      return Math.abs(y + .3 * x) < .65 || Math.abs(x - .38 * y + .09 * y * y) < .58 ? -4 : 0;
    },
  });
}

// Rear view. The arm articulation and jersey number are composited by Arcade.
function shooter({ play }, player) {
  const skin = rampFrom(players[player][0], 6);
  const hair = rampFrom(players[player][1], 6);
  for (const x of [111, 122]) {
    rect(play, x - 3, 34, 6, 8, skin, 3, .45);
    rect(play, x - 3, 41, 6, 4, linen, 4, .43, 1);
    inset(play, shapePoly([[x - 4, 43], [x + 3, 43], [x + 5, 47], [x - 5, 47]]), jersey, 3, .40);
    rect(play, x - 5, 47, 10, 1, linen, 5, .38, 1);
  }
  inset(play, shapePoly([[107, 28], [126, 28], [126, 38], [119, 38],
    [117, 35], [115, 38], [107, 38]]), jersey, 2, .41, 3);
  inset(play, shapePoly([[107, 18], [113, 15], [121, 15], [126, 18],
    [124, 26], [125, 31], [108, 31], [109, 26]]), jersey, 4, .39, 3,
    { pattern: patternOf('weave', { cell: 4, step: 0, relief: 1 }) });
  rect(play, 108, 29, 17, 2, jersey, 6, .37, 1);
  rect(play, 113, 13, 8, 5, skin, 3, .37, 2);
  const head = shapeEllipse(116.5, 11.5, 6.5, 6.5);
  const round = formRound({ of: 'sphere', box: [110, 5, 13, 13], light: [-.6, -.8] });
  surface(play, head, round, skin, 3, .35);
  const cut = [
    [[110, 8], [111, 5], [115, 4], [120, 4], [123, 7], [123, 11], [120, 13], [114, 13], [110, 11]],
    [[110, 7], [112, 4], [118, 3], [122, 5], [124, 8], [122, 12], [115, 13], [110, 11]],
    [[110, 7], [113, 6], [116, 3], [121, 4], [124, 8], [122, 11], [117, 13], [110, 10]],
  ][player];
  surface(play, shapePoly(cut), formHeight(round, { height: (u, v) => (u + v) % 4 < 2 ? .4 : 0 }),
    hair, 3, .32);
}

const scene = app => ({
  camera: { x: 0, y: 0 },
  enter() {
    app.renderer.setEnvironment(env);
    app.renderer.preloadPalette('arcade');
    app.setLayers(bakeScene({
      view: [W, H], size: [W, H], seed: 78,
      layers: [
        { name: 'far', z: .81, parallax: 0 },
        { name: 'fixtures', z: .65, parallax: .7 },
        { name: 'play', z: .48, parallax: 1, finish: true },
      ],
      stages: [{ name: plate, paint({ layers }) {
        if (breakIntro) paintBreakIntro(layers);
        else if (picker) paintPicker(layers, settings);
        else if (maze) paintMaze(plate, layers.play);
        else if (echo) dial(layers);
        else if (plate === 'court') court(layers);
        else if (plate === 'ball') basketball(layers);
        else shooter(layers, Number(plate.slice(-1)));
      } }],
    }).layers);
  },
  render(r) {
    if (plate === 'court') {
      r.addLight({ x: 57, y: 91, radius: 79, intensity: .44, soft: true,
        color: hexToLinear(0xffbf79), kind: 'point' });
    } else if (breakIntro) {
      r.addLight({ x: 113, y: 43, radius: 62, intensity: .34, soft: true,
        color: hexToLinear(0xffcb8b), kind: 'point' });
    } else if (picker) {
      r.addLight({ x: 75, y: 20, radius: 55, intensity: .25, soft: true,
        color: hexToLinear(0xffcb8b), kind: 'point' });
    } else if (plate === 'maze-back' || plate === 'maze-floor') {
      r.addLight({ x: 74, y: 58, radius: 112, intensity: .30, soft: true,
        color: hexToLinear(0xffdca9), kind: 'point' });
    } else if (active >= 0) {
      const [x, y] = padCenters[active];
      r.addLight({ x, y, radius: 29, intensity: .35, soft: true,
        color: hexToLinear(pads[active][8]), kind: 'point' });
    }
  },
  boxes: () => {
    if (picker) return pickerBoxes(settings);
    return plate.startsWith('shooter') ? [{ name: 'shooter', x: 106, y: 3, w: 22, h: 45 }] : [];
  },
});

const app = await createApp({
  canvas: document.getElementById('view'), width: W, height: H,
  scenes: { main: scene }, initial: 'main',
});
app.start();
