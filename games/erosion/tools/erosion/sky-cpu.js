// Erosion's daylight (sky.js, MIT; vendor/LICENSE) on the CPU: the sun's illuminance and colour, kelvinToLinear,
// and three's SkyMesh (r187, examples/jsm/objects/SkyMesh.js: Preetham's model, no sun disc, no clouds) with his
// settings, measured over the upper hemisphere and tinted and scaled as his sky.update() does. Where his sky is a
// 128-texel cube map, this evaluates the same function per direction.
import { SUN, sunDirection } from './vendor/canyon.js';

const SOLAR = 128000, SOLAR_KELVIN = 5778, SKY_KELVIN = 13000;
const WAVELENGTHS = [.61, .55, .465], TURBIDITY = .045, ANGSTROM = 1.3, OZONE = .29, OZONE_ABSORPTION = [.12, .085, .01];
const skyIlluminance = elevation => (.8 + 15.5 * Math.sqrt(Math.max(0, Math.sin(elevation * Math.PI / 180)))) * 1000;

export function kelvinToLinear(kelvin) {
  const T = Math.max(1667, Math.min(25000, kelvin)), t = 1e3 / T, t2 = t * t, t3 = t2 * t;
  const x = T <= 4000 ? -.2661239 * t3 - .234358 * t2 + .8776956 * t + .17991 : -3.0258469 * t3 + 2.1070379 * t2 + .2226347 * t + .24039;
  const x2 = x * x, x3 = x2 * x;
  const y = T <= 2222 ? -1.1063814 * x3 - 1.3481102 * x2 + 2.18555832 * x - .20219683
    : T <= 4000 ? -.9549476 * x3 - 1.37418593 * x2 + 2.09137015 * x - .16748867
    : 3.081758 * x3 - 5.8733867 * x2 + 3.75112997 * x - .37001483;
  const X = x / y, Z = (1 - x - y) / y;
  const r = 3.2404542 * X - 1.5371385 - .4985314 * Z, g = -.969266 * X + 1.8760108 + .041556 * Z, b = .0556434 * X - .2040259 + 1.0572252 * Z;
  const luminance = .2126 * r + .7152 * g + .0722 * b;
  return [Math.max(0, r) / luminance, Math.max(0, g) / luminance, Math.max(0, b) / luminance];
}

export function sunlight(elevation) {
  const h = Math.max(0, elevation);
  const airMass = 1 / (Math.sin(h * Math.PI / 180) + .50572 * (h + 6.07995) ** -1.6364);
  let color = kelvinToLinear(SOLAR_KELVIN);
  const transmitted = WAVELENGTHS.map((l, i) => Math.exp(-(.008735 * l ** -4.08 + TURBIDITY * l ** -ANGSTROM + OZONE * OZONE_ABSORPTION[i]) * airMass));
  color = color.map((c, i) => c * transmitted[i]);
  const luminance = .2126 * color[0] + .7152 * color[1] + .0722 * color[2];
  return { illuminance: elevation > 0 ? SOLAR * luminance : 0, color: color.map(c => c / luminance) };
}

// SkyMesh with Erosion's uniforms: turbidity 2, rayleigh 1.2, mieCoefficient .0055, mieDirectionalG .8.
const SKY = { turbidity: 2, rayleigh: 1.2, mie: .005 * 2.2 / 2, g: .8 };
function skyMeshRadiance(dx, dy, dz, sun) {
  const e = 2.718281828459045, cutoffAngle = 1.6110731556870734, steepness = 1.5, EE = 1000;
  const totalRayleigh = [5.804542996261093E-6, 1.3562911419845635E-5, 3.0265902468824876E-5];
  const MieConst = [1.8399918514433978E14, 2.7798023919660528E14, 4.0790479543861094E14];
  const zc = Math.max(-1, Math.min(1, sun[1]));
  const sunE = EE * Math.max(0, 1 - Math.pow(e, -(cutoffAngle - Math.acos(zc)) / steepness));
  const sunfade = 1 - Math.min(1, Math.max(0, 1 - Math.exp(sun[1] / 450000)));
  const rc = SKY.rayleigh - (1 - sunfade);
  const betaR = totalRayleigh.map(v => v * rc);
  const c = .2 * SKY.turbidity * 10E-18, betaM = MieConst.map(v => .434 * c * v * SKY.mie);
  const pi = Math.PI, zenithAngle = Math.acos(Math.max(0, dy));
  const inverse = 1 / (Math.cos(zenithAngle) + .15 * Math.pow(93.885 - zenithAngle * 180 / pi, -1.253));
  const sR = 8.4E3 * inverse, sM = 1.25E3 * inverse;
  const cosTheta = dx * sun[0] + dy * sun[1] + dz * sun[2];
  const rPhase = .05968310365946075 * (1 + Math.pow(cosTheta * .5 + .5, 2));
  const g2 = SKY.g * SKY.g, mPhase = .07957747154594767 * (1 - g2) / Math.pow(1 - 2 * SKY.g * cosTheta + g2, 1.5);
  const out = [0, 0, 0], horizon = Math.min(1, Math.max(0, Math.pow(1 - sun[1], 5)));
  for (let k = 0; k < 3; k++) {
    const Fex = Math.exp(-(betaR[k] * sR + betaM[k] * sM));
    const ratio = (betaR[k] * rPhase + betaM[k] * mPhase) / (betaR[k] + betaM[k]);
    let Lin = Math.pow(sunE * ratio * (1 - Fex), 1.5);
    Lin *= 1 + (Math.pow(sunE * ratio * Fex, .5) - 1) * horizon;
    const L0 = .1 * Fex;
    out[k] = (Lin + L0) * .04 + [0, .0003, .00075][k];
  }
  return out;
}

// The sky as Erosion's createSky() leaves it: radiance(direction) is what its cube texture holds (tinted), and
// `scale` what scene.backgroundIntensity and the bake multiply it by.
export function createSky() {
  const toSun = [sunDirection.x, sunDirection.y, sunDirection.z];
  const { illuminance, color } = sunlight(SUN.elevation);
  const N = 4096, mean = [0, 0, 0];
  for (let i = 0; i < N; i++) {
    const y = 1 - (i + .5) / N, r = Math.sqrt(Math.max(0, 1 - y * y)), phi = i * Math.PI * (3 - Math.sqrt(5));
    const L = skyMeshRadiance(r * Math.cos(phi), y, r * Math.sin(phi), toSun);
    for (let k = 0; k < 3; k++) mean[k] += L[k] * y * 2 * Math.PI / N;
  }
  const relative = mean[0] * .2126 + mean[1] * .7152 + mean[2] * .0722;
  const k = kelvinToLinear(SKY_KELVIN), tint = [k[0] * relative / mean[0], k[1] * relative / mean[1], k[2] * relative / mean[2]];
  const scale = skyIlluminance(SUN.elevation) / relative;
  const radiance = (x, y, z) => { const L = skyMeshRadiance(x, y, z, toSun); return [L[0] * tint[0], L[1] * tint[1], L[2] * tint[2]]; };
  return { toSun, illuminance, color, tint, scale, radiance };
}
