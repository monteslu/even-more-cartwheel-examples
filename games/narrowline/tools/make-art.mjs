// The launcher art (art/): background, title, cover, icon, logo and the screenshots, composed with ImageMagick from the
// game's own frames (3840x2160 from the cart through romdev, no HUD) that tools/capture-art.mjs writes to
// out/art/narrowline/. The name is set in DejaVu Sans Bold (the system's free font). Run after capture-art.mjs:
//   node games/narrowline/tools/make-art.mjs
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, writeFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const G = join(dirname(fileURLToPath(import.meta.url)), '..');
const ROOT = join(G, '..', '..');
const SRC = join(ROOT, 'out', 'art', 'narrowline'), ART = join(G, 'art');
mkdirSync(ART, { recursive: true });
const FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf';
const im = (...a) => execFileSync('convert', a.flat(), { stdio: 'inherit' });
const src = (n) => { const p = join(SRC, `${n}.png`); if (!existsSync(p)) throw new Error(`no ${p}: run tools/capture-art.mjs`); return p; };
// the logo: the name in one line, warm cream inside a dark rim and a wide dark outline with a drop shadow, on
// transparency (the art check wants it 1280 wide or more; it must read at a launcher grid's size over any picture)
const word = (fill, stroke, offset) => ['-fill', fill, '-stroke', fill, '-strokewidth', String(stroke), '-annotate', offset, 'NARROWLINE'];
im('-size', '3000x700', 'xc:none', '-font', FONT, '-pointsize', '300', '-gravity', 'center', '-kerning', '18',
  ...word('#1a0c05', 30, '+14+20'), ...word('#3b1c0c', 38, '+0+0'), ...word('#c9773a', 14, '+0+0'), ...word('#fff0dc', 3, '+0+0'),
  '-trim', '+repage', '-bordercolor', 'none', '-border', '24', join(ART, 'logo.png'));

// the screenshots, as they are
const SHOTS = [
  ['ember', 'Ember Slot: the steel ball rolls on through the sand, sunlight pouring down the slot ahead'],
  ['ember-deep', 'Deeper in Ember Slot: pools of sun on the sand where the walls open overhead'],
  ['copper', 'Copper Narrows: light bounced warm down the cross-bedded sandstone'],
  ['salt', 'Saltlight Gorge: the ball rolls on past stones fallen from the walls'],
];
SHOTS.forEach(([n], i) => im(src(n), '-resize', '1920x1080!', '-quality', '88', join(ART, `shot-${i + 1}.jpg`)));
// background: the brightest view; title: the same, a little darker, with the logo over it
im(src('copper'), '-resize', '1920x1080!', '-quality', '88', join(ART, 'background.jpg'));
im(src('copper'), '-resize', '1920x1080!', '-brightness-contrast', '-14x-3',
  '(', join(ART, 'logo.png'), '-resize', '1200x', ')', '-gravity', 'north', '-geometry', '+0+90', '-composite', '-quality', '88', join(ART, 'title.jpg'));
// cover: portrait 2:3 from the middle of the first frame (1440x2160 of the 4K frame, the ball and the slot above it),
// the name across the top
im(src('ember'), '-gravity', 'center', '-crop', '1440x2160+0+0', '+repage', '-resize', '1200x1800!', '-quality', '90', join(ART, 'cover.jpg'));
execFileSync(join(ROOT, 'scripts', 'cover-name.sh'), [join(ART, 'cover.jpg'), join(ART, 'logo.png')], { stdio: 'inherit' });
// icon: the ball, square
im(src('ember'), '-gravity', 'center', '-crop', '1100x1100+0+260', '+repage', '-resize', '512x512', join(ART, 'icon.png'));
writeFileSync(join(ART, 'art.json'), JSON.stringify({
  icon: 'icon.png', cover: 'cover.jpg', background: 'background.jpg', logo: 'logo.png', title: 'title.jpg',
  screenshots: SHOTS.map(([, label], i) => ({ path: `shot-${i + 1}.jpg`, label })),
}, null, 2) + '\n');
console.log('art written to', ART);
