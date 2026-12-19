// Extracts gameplay tables from main.js by evaluating the literal blocks (exact values), then annotates them.
// usage: node extract.js <main.js> <outDir>
const fs = require('fs'), path = require('path'), vm = require('vm');
const [, , SRC, OUT] = process.argv;
const L = fs.readFileSync(SRC, 'utf8').split(/\r?\n/);
const lines = (a, b) => L.slice(a - 1, b).join('\n');
const find = (re, from = 1) => { for (let i = from - 1; i < L.length; i++) if (re.test(L[i])) return i + 1; throw new Error('not found ' + re); };
// block from a start line to the first line (>= start) matching end
const block = (startRe, endRe) => { const a = find(startRe); const b = find(endRe, a); return [a, b]; };
const rng = (a, b) => `src/main.js:${a}-${b}`;
fs.mkdirSync(OUT, { recursive: true });

// sandbox with the few globals the literal blocks touch
const ctx = vm.createContext({ GAME: { wave: 0, fin: 0, nums: [] }, PROF: {}, BEST: {}, Math, Set, Object, Array, JSON });
const run = (code) => vm.runInContext(code, ctx);
const hex = (v) => (typeof v === 'number' ? '#' + v.toString(16).padStart(6, '0') : v);

// ---------------------------------------------------------------- locate everything
const R = {};
R.guns = block(/^const GUNS = \{/, /^\};/);
R.slots = [find(/^const SLOTS = /), find(/^const MODES = /)];
R.load = find(/^const LOAD = \{/);
R.vmFor = block(/^const VM_FOR = \{/, /\};\s*$/);
R.att = block(/^const ATT_GUN = /, /^const attName = /);
R.shot = block(/^const SHOT = \{/, /^let SHOT_OF/);
R.body = [find(/^const BODY = \{/), find(/^const BODY_NAME = /)];
R.boxes = block(/^const PLAYER_BOXES = /, /^const UPRIGHT = /);
R.eyeSlack = find(/^const EYE_SLACK = /);
R.mobs = block(/^const MOBS = \{/, /^MOBS\.rig = /);
R.bosses = [find(/^MOBS\.captain = /), find(/^MOBS\.colonel = /)];
R.rig = find(/^const RIG = \{/);
R.story = block(/^const STORY = \{/, /^const storyChapter = /);
R.storyList = block(/^function storyList\(n\)/, /^}/);
R.waveList = block(/^function waveList\(n\)/, /^}/);
R.site = block(/^const SITE = \(\(\) => \{/, /^\}\)\(\);/);
R.siteDone = block(/^function siteDone\(k, mine\)/, /^}/);
R.relics = block(/^const RELICS = \{/, /^};/);
R.perks = block(/^const PERKS = \{/, /^};/);
R.boxCost = find(/^const BOX_COST = /);
R.degrees = block(/^const DEGREES = \[/, /^\];/);
R.bodies = find(/^const BODIES = /);
R.rankNeed = find(/^const rankNeed = /);
R.ach = block(/^const ACH = \{/, /^};/);
R.forge = block(/^const FORGE_COST = /, /^const finishOf = /);
R.lash = find(/^const LASH = \{/);
R.diff = find(/^const DIFF = \{/);
R.mobAdd = block(/^function mobAdd\(/, /^}/);
R.mobKill = block(/^function mobKill\(/, /^}/);
R.mobsSim = block(/^function mobsSim\(t, dt\)/, /^function mobsFrame/);
R.fire = block(/^function fire\(\) \{/, /^}/);
R.magOf = find(/^const magOf = /);
R.relTime = find(/^const relTime = /);
R.hpMax = find(/^const hpMax = /);
R.updateWalk = block(/^function updateWalk\(dt\)/, /^}/);
R.walk = find(/^const walk = \{ pos/);
R.jump = find(/^function jump\(\)/);
R.regen = find(/perk\('ale'\) \? 3 : 6/);
R.takeDamage = block(/^function takeDamage\(/, /^}/);
R.hall = find(/^  function hall\(o\)/);
R.chapmanDoors = find(/doorReg\(0, 4\.88/);
R.lodgeChalk = find(/chalkReg\(2\.1, 2\.3, hd - 0\.3, Math\.PI, 'lever', 500\)/);
R.chapmanChalk = find(/chalkReg\(6\.7, 2\.0, 0\.25, -Math\.PI \/ 2, 'lmg', 2000\)/);
R.halls = L.map((l, i) => (/^  hall\(\{ cost:/.test(l) ? i + 1 : 0)).filter(Boolean);
R.doorUse = block(/^function doorUse\(\)/, /^}/);
R.chalkUse = block(/^function chalkUse\(\)/, /^}/);
R.boxGrant = block(/^function boxGrant\(\)/, /^}/);
R.shopsPlace = block(/^function shopsPlace\(\)/, /^}/);
R.statusHit = block(/^function statusHit\(/, /^}/);
R.statusFrame = block(/^function statusFrame\(/, /^}/);
R.explode = block(/^function explode\(/, /^}/);
R.boltsFrame = block(/^function boltsFrame\(/, /^}/);
R.rigStrike = block(/^function rigStrike\(/, /^}/);
R.rigStrikeFrame = block(/^function rigStrikeFrame\(/, /^}/);
R.wavesFrame = block(/^function wavesFrame\(/, /^}/);
R.lashLand = block(/^function lashLand\(/, /^}/);
R.lashTry = find(/dist < LASH\.min \|\| dist > LASH\.max \|\| t - mb\.born < 2\.5/);
R.gateStep = block(/^function gateStep\(/, /^}/);
R.winUse = find(/^function winUse\(\)/);
R.streak = block(/^function streakHit\(\)/, /^}/);
R.drops = block(/^function dropMaybe\(mb\)/, /^}/);
R.dropsFrame = block(/^function dropsFrame\(t\)/, /^}/);
R.gameReset = block(/^function gameReset\(/, /^}/);
R.relicTake = block(/^function relicTake\(r\)/, /^}/);
R.relicsFrame = block(/^function relicsFrame\(t, dt\)/, /^}/);
R.roundCheck = block(/^function roundCheck\(\)/, /^}/);
R.modeInfo = block(/^const MODE_INFO = \{/, /^};/);
R.pvpKill = find(/PV\.kills\+\+; addPts\(150\)/);
R.respawn = find(/t - PV\.deadAt > 3\) spawn\(\)/);
R.gsClass = find(/^const gsClass = /);
R.gsStats = block(/^function gsStats\(/, /^}/);
R.fov = find(/const want = Math\.max\(14, sceneSet\.fov/);
R.sceneDef = find(/^const SCENE_DEF = /);
R.forgeUse = block(/^function forgeUse\(deny\)/, /^}/);
R.mobSpawn = block(/^function mobSpawn\(type\)/, /^}/);
R.beesCome = block(/^function beesCome\(/, /^}/);
R.storySite = find(/^function storySite\(t\)/);
R.storyCleared = block(/^function storyCleared\(n\)/, /^}/);
R.bellRing = find(/^function bellRing\(mine\)/);
R.useScope = find(/^const useScope = /);
R.attFx = find(/^function attFx\(/);
R.attOn = find(/^const attOn = /);
R.townBoard = find(/const vals = \[9, 15, 27, 36, 45\]/);
R.storyNums = find(/^const storyNums = /);
R.survivalCheck = block(/^function survivalCheck\(\)/, /^}/);
R.hurtMob = block(/^function hurtMob\(/, /^}/);
R.entityHit = block(/^function entityHit\(/, /^}/);
R.walkSolid = find(/^function walkSolid\(\)/);
R.dmgNote = find(/^function dmgNote\(/);
const HUD = fs.readFileSync(path.join(path.dirname(SRC), 'hud.js'), 'utf8').split(/\r?\n/);
const hudMobLine = HUD.findIndex((l) => /^const MOB_NAME = /.test(l)) + 1;
const MOB_NAME = vm.runInNewContext('(' + HUD[hudMobLine - 1].replace(/^const MOB_NAME = /, '').replace(/;\s*$/, '') + ')');

// ---------------------------------------------------------------- evaluate the literal tables
run(lines(...R.guns).replace('const GUNS =', 'var GUNS ='));
run(lines(...R.slots).replace(/^const /gm, 'var '));
run(L[R.load - 1].replace(/^const /, 'var '));
run(lines(...R.att).replace(/^const /gm, 'var ').replace(/^let ATTSEL.*$/m, '').replace(/^function attSet[\s\S]*$/m, ''));
run(lines(...R.shot).replace(/^const /, 'var ').replace(/^let SHOT_OF.*$/m, ''));
run(lines(...R.body).replace(/^const /gm, 'var '));
run(lines(...R.boxes).replace(/^const /gm, 'var '));
run(L[R.eyeSlack - 1].replace(/^const /, 'var '));
run(lines(...R.mobs).replace(/^const /gm, 'var '));
run(lines(...R.bosses));
run(lines(...R.story).replace(/^const STORY/, 'var STORY').replace(/^const storyChapter.*$/m, ''));
run(lines(...R.site).replace(/^const SITE/, 'var SITE'));
run(lines(...R.relics).replace(/^const /, 'var '));
run(lines(...R.perks).replace(/^const /, 'var '));
run(L[R.boxCost - 1].replace(/^const BOX_COST = (\d+).*$/, 'var BOX_COST = $1;'));
run(lines(...R.degrees).replace(/^const /, 'var '));
run(L[R.bodies - 1].replace(/^const /, 'var '));
run(L[R.rankNeed - 1].replace(/^const /, 'var '));
run(lines(...R.ach).replace(/^const /, 'var '));
run(lines(...R.forge).replace(/^const /gm, 'var '));
run(L[R.lash - 1].replace(/^const /, 'var '));
run(L[R.diff - 1].replace(/^const /, 'var '));
run(lines(...R.modeInfo).replace(/^const /, 'var '));
run(lines(...R.vmFor).replace(/^const /, 'var '));
const G = (n) => ctx[n];

// ---------------------------------------------------------------- port changes
// Gameplay the port changes on purpose. Kept here, not hand-edited into Data/, so a re-extract keeps them.
const PORT = {
  weaponStatus: {   // extra weapons.csv columns; every other weapon gets 0 / 0 / 0 / 1
    flame: { BurnDuration: 2.2, BurnDps: 10 },
    ray: { SlowDuration: 3.5, SlowSpeedFactor: 0.4 },
  },
  weaponNotes: {
    burn: "The browser game's flamethrower burn (2.2 s) was visual only. In the port, flame hits set the target alight for BurnDuration seconds at BurnDps (flamethrower: 2.2 s at 10/s, ticking every 0.25 s). A new hit refreshes the timer instead of stacking. Armoured targets (the Rig) don't burn.",
    slow: 'Ray pistol slow moved into columns SlowDuration 3.5 s / SlowSpeedFactor 0.4 (values unchanged).',
    viewModelHip: 'VmHipX..VmHipRoll (+ VmHipScale, a size multiplier about the camera, hip only): a hip pose the port adds on top of the authored view model clips (lower and further right for long guns, canted in), faded out while aiming. The browser drew the clips as authored.',
    viewModel: 'ViewModel is the browser VM_FOR entry: the folder under /Game/Imported/BrowserGame/Viewmodels whose clips are named <ViewModel><clip>. ViewModelMesh is that folder\'s gun skeletal mesh; the arms are always "arms".',
  },
  // First-person hip pose on top of the authored clips (cm and degrees, camera space: X forward, Y right, Z up; yaw +
  // turns the muzzle right). It fades out while aiming, so sight alignment is untouched. By weapon type, then per weapon.
  viewModelHip: {
    long: { VmHipX: -2, VmHipY: 3, VmHipZ: -3, VmHipPitch: 0, VmHipYaw: -3, VmHipRoll: -4 },
    side: { VmHipX: 0, VmHipY: -1, VmHipZ: 0.5, VmHipPitch: 0, VmHipYaw: -2, VmHipRoll: 0 },
    melee: { VmHipX: 0, VmHipY: 0, VmHipZ: 0, VmHipPitch: 0, VmHipYaw: 0, VmHipRoll: 0 },
    weapons: {
      smg: { VmHipX: -5, VmHipY: 5, VmHipZ: -3.5, VmAdsX: 14 },   // ADS: push the stock end away from the eye   // the grease gun sits high and big: tuck it back, right and down
      crossbow: { VmHipY: 7, VmHipZ: -9 },   // tall reflex sight: sink it low and right so it stays out of the hip view
      maul: { VmHipY: 6, VmHipZ: -6 },   // slide the hold right and down, so the left sleeve stays off the bottom of the screen
      minigun: { VmHipY: 6, VmHipZ: -5, VmHipScale: 0.55 },   // heavy and huge: drawn at 55% at the hip, held low
      nade: { VmHipY: 5 },
      plasma: { VmHipY: 5, VmHipZ: -3 },
      sawn: { VmHipY: 5 },
      rocket: { VmHipY: 5, VmHipZ: -1, VmAdsX: 22 },
    },
  },
  // Procedural finger grip family per weapon (Data/grip_poses.txt defines the poses; empty = the clips' own fingers).
  gripFamily: {
    pistol: 'pistol', revolver: 'pistol', mpistol: 'pistol', ray: 'pistol', flint: 'pistol',
    smg: 'rifle', carbine: 'rifle', battle: 'rifle', lever: 'rifle', bolt: 'rifle', rail: 'rifle', lmg: 'rifle', autoshot: 'rifle',
    pump: 'shotgun', sawn: 'shotgun',
    minigun: 'heavy', rocket: 'heavy', nade: 'heavy', plasma: 'heavy', flame: 'heavy', crossbow: 'heavy',
    claw: 'melee1', sword: 'melee1', trowel: 'melee1', maul: 'melee2',
  },
  enemyNotes: {
    rigRanged: 'The browser Rig had ranged=1 but its shockwave branch always ran first, so it never threw fireballs. The port cycles shockwave -> strike -> fireball volley (3 bolts, 5 when frenzied, 14 damage each like the wisp\'s, 9.5 m/s, plus a 1.5 s burn).',
    rigStrike: 'Strike radius 3.35 m and damage 32 were hard-coded; they are now properties of ULDSRigAttackComponent. Frenzied (below 45% HP) the Rig marks a strike under every player instead of the nearest one.',
    rigArmour: 'Armour is the State.Armoured tag: only HitZone.WeakPoint (bones named eye*/weak*) takes damage, explosions included.',
  },
};

// The gun mesh of each imported view model, read from the imported content: Interchange sometimes suffixes a hash
// (pump_<hash>), so the name can't be predicted from the GLB. It is the skeletal mesh that is neither the arms
// nor one of the <ViewModel><clip> animations.
const VM_CLIPS = new Set(['ads', 'draw', 'fire', 'fire_ads', 'fire_last', 'holster', 'idle', 'inspect', 'reload', 'reload_empty',
  'sprint', 'walk', 'cycle', 'cycle_ads', 'spin', 'slash_a', 'slash_b', 'stab']);
const VM_DIR = path.join(__dirname, '..', '..', 'Content', 'Imported', 'BrowserGame', 'Viewmodels');
const vmMesh = (vmName) => {
  const dir = path.join(VM_DIR, vmName, vmName, 'SkeletalMeshes');
  if (!fs.existsSync(dir)) return '';
  const found = fs.readdirSync(dir).filter((f) => f.endsWith('.uasset')).map((f) => f.slice(0, -7))
    .filter((n) => n !== 'arms' && n !== 'root_Skeleton' && !n.endsWith('_PhysicsAsset') && !(n.startsWith(vmName) && VM_CLIPS.has(n.slice(vmName.length))));
  if (found.length !== 1) throw new Error(`view model ${vmName}: expected one gun mesh in ${dir}, found ${JSON.stringify(found)}`);
  return found[0];
};
const GUNS = G('GUNS'), ATT = G('ATT'), MOBS = G('MOBS'), STORY = G('STORY'), SITE = G('SITE');

const write = (name, obj) => fs.writeFileSync(path.join(OUT, name), JSON.stringify(obj, null, 2) + '\n');
const csvCell = (v) => { if (v === undefined || v === null) return ''; const s = typeof v === 'boolean' ? (v ? 'true' : 'false') : String(v); return /[",\n]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s; };
const writeCsv = (name, cols, rows) => fs.writeFileSync(path.join(OUT, name), [cols.join(','), ...rows.map((r) => cols.map((c) => csvCell(r[c])).join(','))].join('\r\n') + '\r\n');
const fnText = (f) => f.toString().replace(/\s+/g, ' ');
const SLOT_NAME = Object.fromEntries(G('SLOTS'));
const counts = {};

// ---------------------------------------------------------------- weapons
const gsClass = vm.runInContext('(' + L[R.gsClass - 1].replace(/^const gsClass = /, '').replace(/;\s*$/, '') + ')', ctx);
const SHOT = G('SHOT');
const attSlotsOf = (k) => (GUNS[k].kind === 'melee' ? G('ATT_BLADE') : G('ATT_GUN'));
const weapons = {};
for (const [k, d] of Object.entries(GUNS)) {
  const isMelee = d.kind === 'melee', isProj = d.kind === 'rocket' || d.kind === 'nade';
  const w = {
    name: d.name, slot: d.slot, slotName: SLOT_NAME[d.slot], kind: d.kind || 'bullet', class: gsClass(d),
    damage: d.dmg, pellets: d.pellets || 1, rate: d.rate, automatic: !!d.auto,
  };
  if (!isMelee) {
    w.magazine = d.mag; w.reload = d.rel; w.reloadEffective = +(d.rel * 0.65).toFixed(4);
    if (!isProj) { w.spread = d.spread; w.range = d.range ?? 130; w.rangeIsDefault = d.range === undefined; }
    w.adsZoom = d.zoom ?? 0.8; if (!isProj) { w.headMultiplier = d.head ?? G('BODY').head; w.headMultiplierIsDefault = d.head === undefined; }
    w.scopedByDefault = !!(d.m && d.m.sight === 3);
  } else { w.reach = d.reach; }
  if (isProj) { w.projectileSpeed = d.speed; w.splashRadius = d.splash; if (d.kind === 'nade') { w.projectileUpKick = 3.5; w.projectileGravity = 9.8; } w.projectileLifetime = 6; }
  if (d.quiet) w.quiet = true;
  if (d.tint !== undefined) w.tint = hex(d.tint);
  w.status = k === 'ray' ? { slowMonsters: { seconds: 3.5, speedMultiplier: 0.4 }, slowPlayers: { seconds: 3, speedMultiplier: 0.5 } }
    : d.kind === 'flame' ? { burnVisualSeconds: 2.2, burnDealsDamage: false }
    : !d.kind ? { bleed: { addPerHit: 'dmg*0.06+0.6', cap: 14, seconds: 4, tickInterval: 0.5, tickDamage: 'bleed*0.5', notOn: 'undead monsters and the Rig' } } : null;
  if (SHOT[k]) w.shotSample = { sample: SHOT[k][0], pitch: SHOT[k][1], gain: SHOT[k][2] };
  if (d.snd) w.synthSound = { pitch: d.snd[0], length: d.snd[1], weight: d.snd[2] };
  w.attachments = Object.fromEntries(attSlotsOf(k).map(([s]) => [s, G('attFor')(k, s)]));
  w.model = typeof d.m === 'string' ? d.m : Object.fromEntries(Object.entries(d.m).map(([a, b]) => [a, ['col', 'metal', 'grip', 'coil'].includes(a) ? hex(b) : b]));
  weapons[k] = w;
}
counts.weapons = Object.keys(weapons).length;
write('weapons.json', {
  _source: { table: rng(...R.guns), slots_ladder_modes: rng(...R.slots), shotSamples: rng(...R.shot), fire: rng(...R.fire), magOf: rng(R.magOf, R.magOf), relTime: rng(R.relTime, R.relTime), class: rng(R.gsClass, R.gsClass), attFor: rng(...R.att), statusHit: rng(...R.statusHit), explode: rng(...R.explode), projectiles: rng(...R.boltsFrame) },
  _units: {
    damage: 'hit points per hit (per pellet for shotguns); before body-zone multiplier, forge, perks, attachments', pellets: 'rays per shot', rate: 'seconds between shots / swings',
    magazine: 'rounds', reload: 'seconds, raw table value', reloadEffective: 'seconds actually used: reload * 0.65 (relTime)', spread: 'unitless: each of x,y,z of the unit aim vector gets +-spread uniform noise then is renormalised (~radians)',
    range: 'metres (hitscan trace length; 130 when the table omits it)', adsZoom: 'FOV multiplier while aiming down sights (default 0.8)', headMultiplier: 'damage multiplier on head hits (BODY.head = 2 unless the weapon overrides)',
    reach: 'metres (melee; target radius is added for monsters)', projectileSpeed: 'metres/second', splashRadius: 'metres, linear falloff to 0 at the edge', projectileUpKick: 'm/s added to vertical launch velocity', projectileGravity: 'm/s^2',
    projectileLifetime: 'seconds before a projectile explodes on its own', tint: 'sRGB hex', model: 'procedural view-model parameters (metres / hex colours), visual only',
  },
  _rules: {
    fireDamage: 'dmg * zoneMultiplier * (chain relic ? 2 : 1) * (punch perk ? 1.3 : 1) * (1 + 0.25*forgeLevel) * product(attachment fx.dmg)  [fire()]',
    meleeDamage: 'dmg * same multipliers * (iron bar relic ? 3 : 1); hits everything within reach*attFx(reach) (+monster radius) and within a 60 degree half-angle (dot > 0.5) of the view direction',
    fireInterval: 'rate * (red stone relic ? 0.6 : 1) * attFx(rate)',
    magazineSize: 'round(mag * (kola perk ? 1.5 : 1) * (1 + min(1, 0.1*forgeLevel)) * attFx(mag))',
    reloadTime: 'rel * 0.65 * (fizz perk ? 0.5 : 1) * attFx(rel)',
    spreadUsed: 'spread * attFx(spread) * (aiming ? 0.45*attFx(ads) : attFx(hip)) * (1 + min(1, horizontalSpeed/4)*0.6)',
    rangeUsed: 'range * attFx(range)',
    adsFov: 'max(14, fov * adsZoom * attFx(zoom)) degrees; fov setting default 68',
    viewKick: 'min(0.055, previousKick*exp(-dtSinceLast*17)*0.75 + (0.006 + dmg*pellets*0.00022) * (aiming ? 0.7 : 1) * attFx(kick)) radians, decays exp(-17 t)',
    splashDamage: 'dmg * clamp(1 - dist/splash, 0, 1); applied only if > 1; self damage is half of that at your chest',
    swapDelay: 'cannot fire for 0.3 s after a swap',
    rocketsAndGrenades: 'explode on contact with ground, trees, players (0.5 m radius) or monsters (radius + 0.1 m), or after 6 s',
  },
  loadoutDefault: G('LOAD'), loadoutDefault_source: rng(R.load, R.load),
  weapons,
  _portChanges: PORT.weaponNotes,
});
const ATT_SLOT_COLS = ['muzzle', 'barrel', 'under', 'optic', 'mag', 'stock', 'ammo', 'edge', 'hilt', 'metal'];
writeCsv('weapons.csv', ['Name', 'DisplayName', 'Slot', 'Kind', 'WeaponClass', 'Damage', 'Pellets', 'Rate', 'Automatic', 'Magazine', 'Reload', 'ReloadEffective', 'Spread', 'Range', 'AdsZoom', 'HeadMultiplier', 'ScopedByDefault', 'MeleeReach', 'ProjectileSpeed', 'SplashRadius', 'ProjectileUpKick', 'ProjectileGravity', 'Quiet', 'Tint', 'ShotSample', 'ShotSamplePitch', 'ShotSampleGain', 'SynthPitch', 'SynthLength', 'SynthWeight', ...ATT_SLOT_COLS.map((s) => 'Att_' + s), 'BurnDuration', 'BurnDps', 'SlowDuration', 'SlowSpeedFactor', 'ViewModel', 'ViewModelMesh', 'VmHipX', 'VmHipY', 'VmHipZ', 'VmHipPitch', 'VmHipYaw', 'VmHipRoll', 'VmHipScale', 'VmAdsX', 'GripFamily', 'GripBias', 'GripThumbBias'],
  Object.entries(weapons).map(([k, w]) => ({ Name: k, DisplayName: w.name, Slot: w.slot, Kind: w.kind, WeaponClass: w.class, Damage: w.damage, Pellets: w.pellets, Rate: w.rate, Automatic: w.automatic, Magazine: w.magazine ?? 0, Reload: w.reload ?? 0, ReloadEffective: w.reloadEffective ?? 0,
    Spread: w.spread ?? 0, Range: w.range ?? 0, AdsZoom: w.adsZoom ?? 0, HeadMultiplier: w.headMultiplier ?? 0, ScopedByDefault: !!w.scopedByDefault, MeleeReach: w.reach ?? 0, ProjectileSpeed: w.projectileSpeed ?? 0, SplashRadius: w.splashRadius ?? 0, ProjectileUpKick: w.projectileUpKick ?? 0, ProjectileGravity: w.projectileGravity ?? 0,
    Quiet: !!w.quiet, Tint: w.tint || '', ShotSample: w.shotSample?.sample || '', ShotSamplePitch: w.shotSample?.pitch ?? 0, ShotSampleGain: w.shotSample?.gain ?? 0, SynthPitch: w.synthSound?.pitch ?? 0, SynthLength: w.synthSound?.length ?? 0, SynthWeight: w.synthSound?.weight ?? 0,
    ...Object.fromEntries(ATT_SLOT_COLS.map((s) => ['Att_' + s, (w.attachments[s] || []).join(';')])),
    BurnDuration: 0, BurnDps: 0, SlowDuration: 0, SlowSpeedFactor: 1, ...PORT.weaponStatus[k],
    ViewModel: G('VM_FOR')[k] || '', ViewModelMesh: G('VM_FOR')[k] ? vmMesh(G('VM_FOR')[k]) : '',
    VmHipScale: 1, VmAdsX: 0, GripFamily: PORT.gripFamily[k] || '', GripBias: 0, GripThumbBias: 0, ...PORT.viewModelHip[w.kind === 'melee' ? 'melee' : w.slot === 's' ? 'side' : 'long'], ...PORT.viewModelHip.weapons[k] })));

// ---------------------------------------------------------------- attachments
const attachments = {}, slotLabel = Object.fromEntries([...G('ATT_GUN'), ...G('ATT_BLADE')]);
for (const [id, a] of Object.entries(ATT)) {
  attachments[id] = { name: a.name, energyName: a.cell || null, slot: a.slot, slotName: slotLabel[a.slot], forgeLevel: a.lvl, line: a.line, fx: a.fx, fitsRule: a.fits ? fnText(a.fits) : null,
    weapons: Object.keys(GUNS).filter((k) => G('attFor')(k, a.slot).includes(id)) };
}
counts.attachments = Object.keys(attachments).length;
const FX_KEYS = ['dmg', 'spread', 'hip', 'ads', 'kick', 'rate', 'mag', 'rel', 'range', 'reach', 'zoom'];
write('attachments.json', {
  _source: { table: rng(...R.att), attFx: rng(R.attFx, R.attFx), attOn: rng(R.attOn, R.attOn), useScope: rng(R.useScope, R.useScope) },
  _units: { forgeLevel: 'the attachment is fitted only once the weapon has been through the forge this many times in the current game', fx: 'multipliers, multiplied together across fitted attachments (1 when absent): dmg, spread (all stances), hip (hip spread), ads (aimed spread), kick (view climb), rate (time between shots), mag, rel (reload time), range, reach (blade), zoom (ADS FOV)', energyName: 'name shown instead when the weapon has a kind (energy/flame/launcher)' },
  slots: { gun: G('ATT_GUN'), blade: G('ATT_BLADE') },
  compatibility: { boxMagazines: [...G('BOX_MAGS')], tubeMuzzles: [...G('TUBE_MUZZLES')], bodyMounts: [...G('BODY_MOUNTS')], attForSource: fnText(G('attFor')) },
  scopeRule: 'the scope view is used when the weapon model has sight === 3 (bolt, lever, rail) or the telescopic sight is chosen and forged in',
  attachments,
});
writeCsv('attachments.csv', ['Name', 'DisplayName', 'EnergyName', 'Slot', 'SlotName', 'ForgeLevel', 'Description', ...FX_KEYS.map((k) => 'Fx_' + k), 'FitsRule', 'Weapons'],
  Object.entries(attachments).map(([id, a]) => ({ Name: id, DisplayName: a.name, EnergyName: a.energyName || '', Slot: a.slot, SlotName: a.slotName, ForgeLevel: a.forgeLevel, Description: a.line, ...Object.fromEntries(FX_KEYS.map((k) => ['Fx_' + k, a.fx[k] ?? 1])), FitsRule: a.fitsRule || '', Weapons: a.weapons.join(';') })));

// ---------------------------------------------------------------- enemies
const BOUNTY = { rig: 600, colonel: 900, captain: 400, ruffian: 250, brute: 130, wisp: 80, bee: 30 }; // checked against the mobKill line below
if (!lines(...R.mobKill).includes("addPts({ rig: 600, colonel: 900, captain: 400, ruffian: 250, brute: 130, wisp: 80, bee: 30 }[mb.type] || 60)")) throw new Error('bounty line changed');
const UPR = { shambler: 1, brute: 1, ruffian: 1, captain: 1, colonel: 1 };
const enemies = {};
for (const [k, T] of Object.entries(MOBS)) {
  enemies[k] = { name: T.title || MOB_NAME[k] || k, title: T.title || null, hp: T.hp, speed: T.speed, damage: T.dmg, cooldown: T.cool, reach: T.reach, radius: T.r, height: T.h, scale: T.scale ?? 1, soundPitch: T.pitch,
    undead: !!T.undead, musket: !!T.musket, bayonetDamage: T.stab ?? null, ranged: !!T.ranged, flies: !!T.fly, shockwave: !!T.wave,
    hpScaling: k === 'rig' ? 'hp * (1 + 0.6 * otherPlayers)' : k === 'ruffian' ? 'hp * (1 + wave/15)' : 'hp * (1 + wave*0.04)',
    hitboxes: k === 'rig' ? 'eyes only (2 spheres r 0.46 m); body is an armour box 2.7 x h x 2.7 m' : UPR[k] ? 'MOB_BOXES (see hit_zones.json), scaled by radius and height' : 'one box r x h; the top 22% (above 0.78*h) counts as head',
    bounty: BOUNTY[k] ?? 60, derivedFrom: k === 'captain' || k === 'colonel' ? 'shambler' : null };
}
counts.enemies = Object.keys(enemies).length;
const LASH = G('LASH');
write('enemies.json', {
  _source: { table: rng(...R.mobs), bosses: rng(...R.bosses), names: `src/hud.js:${hudMobLine}`, ai: rng(...R.mobsSim), mobAdd: rng(...R.mobAdd), bounties: rng(...R.mobKill), rig: `${rng(R.rig, R.rig)}, ${rng(...R.rigStrike)}, ${rng(...R.rigStrikeFrame)}, ${rng(...R.wavesFrame)}`, lash: `${rng(R.lash, R.lash)}, ${rng(...R.lashLand)}`, gate: rng(...R.gateStep), hurtMob: rng(...R.hurtMob) },
  _units: { hp: 'hit points (base, before scaling)', speed: 'metres/second', damage: 'hit points per attack (musket shot / fireball / shockwave for those types)', cooldown: 'seconds between attacks', reach: 'metres: attack range', radius: 'metres (collision/hit half-width)', height: 'metres', scale: 'visual + group scale', bayonetDamage: 'hit points, musket users within 2.3 m', bounty: 'points to the killer' },
  _rules: {
    speedScaling: 'speed * (1 + min(0.5, wave*0.02)) * (slowed ? 0.4 : 1)',
    damageToPlayer: 'monster damage is multiplied by difficulty (easy 0.6, normal 1, hard 1.5) and by 0.3 under The Fifteen relic; clamped to 300 per hit',
    melee: 'attacks when dist < reach, cooldown elapsed and at least 1 s since spawn; approaches while dist > reach*0.7',
    musket: { engageWithin: 13, bayonetRange: 2.3, bayonetCooldown: 1.2, cooldownJitter: '[0.85,1.15] x cooldown', hitChance: 'clamp(0.86 - dist*0.021 - targetSpeed*0.07, 0.18, 0.86) (0.1 instead of speed term for remote players)', muzzleHeight: 1.38, blockedLosWait: 0.5, blockedLosAdvance: 1.6 },
    ranged: { fireballSpeed: 9.5, fireballLaunchHeight: 1.6, keepAwayBelow: 7, approachAbove: 13, retreatFactor: -0.7, strafeAmplitude: 'speed*0.6', fireballHitRadius: 0.55 },
    flying: { weaveAmplitude: 'speed*0.75', weaveFrequency: 2.2 },
    rig: { eyeRadius: 0.46, armourHalfWidth: 1.35, playerPushRadius: 2.2, alternates: 'odd attacks: shockwave ring; even attacks: ground strike', frenzyBelowHpFraction: 0.45, frenzyCooldownMultiplier: 0.82,
      shockwave: { startRadius: 0.4, expandSpeed: 13, maxRadius: 66, hitBand: 0.6, jumpClearance: 0.28, damage: 'MOBS.rig.dmg (24)' },
      strike: { radius: 3.35, warning: 1.7, warningFrenzied: 1.4, damage: 32, verticalTolerance: 2.5, maxActive: 8 }, deathBlastVisual: 6 },
    craftsmanBraces: { ...LASH, _units: 'min/max/reach/dist/H/hold/near metres; cool/dur seconds; out/snap/catch/fling/home seconds into the move', cooldownJitter: '[0.85,1.15] x cool', notBeforeAge: 2.5, landingDamage: 'round(clamp(12 + (v - 6)*2.2, 12, 25)) where v = hypot(vy, horizontalSpeed*0.5)', indoorThrow: 3.5, indoorHeight: 0.5 },
    breaches: { boardsMax: 5, tearInterval: '1.25 + rand*0.5 s per plank', approachOffset: 1.1, entryOffset: 1.7, spawnDelay: 1.7 },
    statusSlow: 'ray pistol: 3.5 s at 0.4x speed',
  },
  enemies,
  _portChanges: PORT.enemyNotes,
});
writeCsv('enemies.csv', ['Name', 'DisplayName', 'HP', 'Speed', 'Damage', 'Cooldown', 'Reach', 'Radius', 'Height', 'Scale', 'SoundPitch', 'Undead', 'Musket', 'BayonetDamage', 'Ranged', 'Flies', 'Shockwave', 'Bounty', 'HpScaling', 'DerivedFrom'],
  Object.entries(enemies).map(([k, e]) => ({ Name: k, DisplayName: e.name, HP: e.hp, Speed: e.speed, Damage: e.damage, Cooldown: e.cooldown, Reach: e.reach, Radius: e.radius, Height: e.height, Scale: e.scale, SoundPitch: e.soundPitch, Undead: e.undead, Musket: e.musket, BayonetDamage: e.bayonetDamage ?? 0, Ranged: e.ranged, Flies: e.flies, Shockwave: e.shockwave, Bounty: e.bounty, HpScaling: e.hpScaling, DerivedFrom: e.derivedFrom || '' })));

// ---------------------------------------------------------------- perks
const PERK_FX = { tonic: { maxHealth: 175, refillOnDrink: true }, fizz: { reloadTimeMultiplier: 0.5 }, punch: { damageMultiplier: 1.3 }, ale: { regenDelay: 3, regenRate: 20 }, lager: { moveSpeedMultiplier: 1.2, moveSpeedCap: 1.7 }, kola: { magazineMultiplier: 1.5, refillsAllMagazines: true } };
const perks = {};
for (const [k, p] of Object.entries(G('PERKS'))) perks[k] = { name: p.name, description: p.what, cost: p.cost, colour: p.col, mark: p.mark, effect: PERK_FX[k] };
counts.perks = Object.keys(perks).length;
write('perks.json', {
  _source: { table: rng(...R.perks), effects: `hpMax ${rng(R.hpMax, R.hpMax)}, magOf ${rng(R.magOf, R.magOf)}, relTime ${rng(R.relTime, R.relTime)}, punch ${rng(...R.fire)}, ale ${rng(R.regen, R.regen)}, lager ${rng(...R.updateWalk)}`, placement: rng(...R.shopsPlace), cost: rng(R.boxCost, R.boxCost) },
  _units: { cost: 'points', regenDelay: 'seconds after last hurt', regenRate: 'hp/second' },
  rules: { machinesPerGame: 4, chosen: 'random 4 of the 6 each game (shopsPlace)', lostOnDeath: true, eachOncePerLife: true },
  perks,
});
writeCsv('perks.csv', ['Name', 'DisplayName', 'Description', 'Cost', 'Colour', 'Mark', 'MaxHealth', 'ReloadTimeMultiplier', 'DamageMultiplier', 'RegenDelay', 'RegenRate', 'MoveSpeedMultiplier', 'MagazineMultiplier'],
  Object.entries(perks).map(([k, p]) => ({ Name: k, DisplayName: p.name, Description: p.description, Cost: p.cost, Colour: p.colour, Mark: p.mark, MaxHealth: p.effect.maxHealth ?? 0, ReloadTimeMultiplier: p.effect.reloadTimeMultiplier ?? 1, DamageMultiplier: p.effect.damageMultiplier ?? 1, RegenDelay: p.effect.regenDelay ?? 0, RegenRate: p.effect.regenRate ?? 0, MoveSpeedMultiplier: p.effect.moveSpeedMultiplier ?? 1, MagazineMultiplier: p.effect.magazineMultiplier ?? 1 })));

// ---------------------------------------------------------------- relics
const RELIC_FX = {
  amber: { refillHealth: true, regenRate: 14 }, chain: { damageMultiplier: 2 }, redstone: { fireIntervalMultiplier: 0.6, noReload: true }, purplestone: { moveSpeedMultiplier: 1.6, moveSpeedCap: 1.7 },
  base: { damageTakenMultiplier: 0.3 }, shard: { everyHitIsHeadshot: true }, heart: { secondLife: true, reviveHealth: 50 }, cairn: { instant: true, monsterRadius: 12, monsterDamage: 170, playerRadius: 10, playerDamage: 45, blastVisualRadius: 9 }, bar: { meleeDamageMultiplier: 3 },
};
const relicsOut = {};
for (const [k, [name, line, secs]] of Object.entries(G('RELICS'))) relicsOut[k] = { name, description: line, duration: secs, effect: RELIC_FX[k] };
counts.relics = Object.keys(relicsOut).length;
write('relics.json', {
  _source: { table: rng(...R.relics), take: rng(...R.relicTake), frame: rng(...R.relicsFrame), effects: `fire ${rng(...R.fire)}, takeDamage ${rng(...R.takeDamage)}, movement ${rng(...R.updateWalk)}` },
  _units: { duration: 'seconds the buff lasts (0 = instant; heart lasts until used)', regenRate: 'hp/second', monsterRadius: 'metres', playerRadius: 'metres' },
  rules: { spawnEvery: 24, firstSpawnAfterReset: 12, maxOnMap: 2, pickupRadius: 1.3, oneBuffAtATime: 'a new relic replaces the current buff', spawnRing: 'radius 5..21 m around (4,2), clamped to x+-32, z+-40, >= 6 m from player; in town: a street spot', onlyIfItemExists: 'a relic only spawns if the Objects library (ITEMS) has an entry with the same key' },
  relics: relicsOut,
});
writeCsv('relics.csv', ['Name', 'DisplayName', 'Description', 'Duration', 'DamageMultiplier', 'MeleeDamageMultiplier', 'DamageTakenMultiplier', 'FireIntervalMultiplier', 'NoReload', 'MoveSpeedMultiplier', 'RegenRate', 'RefillHealth', 'EveryHitIsHeadshot', 'SecondLife', 'ReviveHealth', 'BlastMonsterRadius', 'BlastMonsterDamage', 'BlastPlayerRadius', 'BlastPlayerDamage'],
  Object.entries(relicsOut).map(([k, r]) => { const e = r.effect; return { Name: k, DisplayName: r.name, Description: r.description, Duration: r.duration, DamageMultiplier: e.damageMultiplier ?? 1, MeleeDamageMultiplier: e.meleeDamageMultiplier ?? 1, DamageTakenMultiplier: e.damageTakenMultiplier ?? 1, FireIntervalMultiplier: e.fireIntervalMultiplier ?? 1, NoReload: !!e.noReload, MoveSpeedMultiplier: e.moveSpeedMultiplier ?? 1, RegenRate: e.regenRate ?? 0, RefillHealth: !!e.refillHealth, EveryHitIsHeadshot: !!e.everyHitIsHeadshot, SecondLife: !!e.secondLife, ReviveHealth: e.reviveHealth ?? 0, BlastMonsterRadius: e.monsterRadius ?? 0, BlastMonsterDamage: e.monsterDamage ?? 0, BlastPlayerRadius: e.playerRadius ?? 0, BlastPlayerDamage: e.playerDamage ?? 0 }; }));

// ---------------------------------------------------------------- doors and wall buys (parsed from the hall() calls)
const doors = {}, wallBuys = {};
const slug = (s) => s.toLowerCase().replace(/^the /, '').replace(/[^a-z0-9]+/g, '_').replace(/^_|_$/g, '');
{ // Chapman house doors (doorReg direct)
  const l = L[R.chapmanDoors - 1]; const re = /doorReg\(([^)]*)\)/g; let m;
  while ((m = re.exec(l))) { const a = vm.runInNewContext('[' + m[1].replace(/Math\.PI/g, String(Math.PI)) + ']'); doors[slug(a[6])] = { name: a[6], cost: a[5], building: "Ned Chapman's house", localX: a[0], localZ: a[1], width: a[2], baseY: a[3], height: a[4], line: R.chapmanDoors }; }
}
for (const ln of R.halls) {
  const l = L[ln - 1]; const cost = +l.match(/cost: (\d+)/)[1], name = l.match(/doorName: '([^']+)'/)[1], buys = vm.runInNewContext(l.match(/buys: (\[\[.*?\]\])/)[1]);
  const x = +l.match(/ x: (-?[\d.]+)/)[1], z = +l.match(/ z: (-?[\d.]+)/)[1];
  doors[slug(name)] = { name, cost, building: name, hallX: x, hallZ: z, line: ln, wallBuys: buys.map((b) => b[0]) };
  for (const [key, c, side, along = 0] of buys) wallBuys[key] = { weapon: key, weaponName: GUNS[key].name, cost: c, building: name, door: slug(name), wall: { R: 'right', L: 'left', F: 'front', B: 'back' }[side] || side, alongOffset: along, line: ln };
}
wallBuys.lmg = { weapon: 'lmg', weaponName: GUNS.lmg.name, cost: 2000, building: "Ned Chapman's house", door: 'chapman_house', wall: 'interior wall at house-local x 6.7, facing -x', alongOffset: 0.25, line: R.chapmanChalk };
wallBuys.lever = { weapon: 'lever', weaponName: GUNS.lever.name, cost: 500, building: 'Bentley Lodge', door: null, wall: 'front (inside)', alongOffset: 2.1, line: R.lodgeChalk };
const wbOrder = Object.values(wallBuys).sort((a, b) => a.line - b.line);
counts.doors = Object.keys(doors).length; counts.wall_buys = wbOrder.length;
write('doors.json', {
  _source: { doorReg: rng(R.chapmanDoors, R.chapmanDoors), halls: `src/main.js:${R.halls.join(',')}`, hallFn: rng(R.hall, R.hall), use: rng(...R.doorUse) },
  _units: { cost: 'points', localX: 'metres in the Chapman house frame', hallX: 'metres, building centre in the town frame', width: 'metres', height: 'metres' },
  rules: { lockedOnlyIn: 'survival mode while playing (campaign included); every door stands open otherwise', useRadius: 2.3, openAngle: 1.3, openSpeed: 3.2, sharedInCoop: true },
  doors,
});
write('wall_buys.json', {
  _source: { halls: `src/main.js:${R.halls.join(',')}`, chapman: rng(R.chapmanChalk, R.chapmanChalk), lodge: rng(R.lodgeChalk, R.lodgeChalk), use: rng(...R.chalkUse), mysteryBox: `${rng(R.boxCost, R.boxCost)}, ${rng(...R.boxGrant)}, ${rng(...R.shopsPlace)}` },
  _units: { cost: 'points', alongOffset: 'metres along the wall from its centre' },
  rules: { onlyIn: 'survival mode, in town', useRadius: 1.7, refusedIfCarried: true, grants: 'replaces the weapon in its slot with a full magazine (magOf); no separate ammo purchase exists' },
  wallBuys: Object.fromEntries(wbOrder.map((b) => [b.weapon, b])),
  mysteryBox: { name: "The serpent's egg", cost: G('BOX_COST'), rollSeconds: 1.6, pool: 'every weapon not currently carried or in the loadout, except trowel', movesAfterUses: '5 + floor(rand*4) (5..8)', moveDelay: 3.8, disabledIn: ['gungame'] },
});
writeCsv('wall_buys.csv', ['Name', 'WeaponName', 'Cost', 'Building', 'Door', 'Wall', 'AlongOffset'], wbOrder.map((b) => ({ Name: b.weapon, WeaponName: b.weaponName, Cost: b.cost, Building: b.building, Door: b.door || '', Wall: b.wall, AlongOffset: b.alongOffset })));

// ---------------------------------------------------------------- bounties
write('bounties.json', {
  _source: { kills: rng(...R.mobKill), hits: rng(...R.hurtMob), streak: rng(...R.streak), boards: rng(R.winUse, R.winUse), pvp: rng(R.pvpKill, R.pvpKill), start: rng(...R.gameReset), drops: `${rng(...R.drops)}, ${rng(...R.dropsFrame)}`, dig: rng(...R.siteDone) },
  _units: { all: 'points unless stated' },
  killBounty: { ...BOUNTY, _default: 60, _defaultAppliesTo: Object.keys(MOBS).filter((k) => BOUNTY[k] === undefined) },
  hitPoints: 'max(1, round(damage/3)) per hit on a monster or player',
  streak: { window: 4.5, bonus: 'min(200, 25*run) for run >= 2', names: ['', '', 'Double', 'Triple', 'Fourfold', 'Fivefold', 'Unstoppable (6+)'] },
  boardBreach: 10, boardCooldown: 0.45, playerKill: 150, startingPoints: 500, digChain: 50,
  doublePoints: { seconds: 30, multiplier: 2 },
  xp: 'every positive point award (after double points) also adds the same amount to lifetime XP (degrees.json)',
  drops: { maxOnGround: 6, lifetime: 25, pickupRadius: 1.2, never: ['rig'],
    bee: [{ kind: 'honey', chance: 0.3 }],
    others: [{ kind: 'honey', chance: 0.1 }, { kind: 'double', chance: 0.05 }, { kind: 'gavel', chance: 0.025 }],
    effects: { honey: { heal: 30, onlyIfHurt: true }, double: { doublePointsSeconds: 30 }, gavel: { damageToEveryMonster: 600, exceptRig: true } } },
});

// ---------------------------------------------------------------- forge
write('forge.json', {
  _source: { table: rng(...R.forge), use: rng(...R.forgeUse), effects: `fire ${rng(...R.fire)}, magOf ${rng(R.magOf, R.magOf)}` },
  _units: { cost: 'points' },
  baseCost: G('FORGE_COST'), costPerLevel: 1500, costFormula: 'FORGE_COST + 1500 * currentLevel  (3000, 4500, 6000, ...)',
  damageBonusPerLevel: 0.25, damageFormula: 'x (1 + 0.25 * level)', magazineFormula: 'x (1 + min(1, 0.1 * level))  (capped at +100%)', maxLevel: null, maxLevelNote: 'no cap in code; finishes stop changing past level 10',
  resetOn: 'game reset / gameReset(); kept per weapon key for the current game', refillsMagazine: true, cancelsReload: true, disabledIn: ['gungame'],
  costTable: Array.from({ length: 10 }, (_, i) => ({ toLevel: i + 1, cost: G('FORGE_COST') + 1500 * i })),
  finishes: G('FINISH').map((f, i) => (f ? { level: i, ...f } : null)).filter(Boolean),
  attachmentUnlocks: Object.fromEntries(Object.entries(ATT).map(([id, a]) => [id, a.lvl])),
});

// ---------------------------------------------------------------- degrees
const rankNeed = G('rankNeed');
counts.degrees = G('DEGREES').length;
write('degrees.json', {
  _source: { table: rng(...R.degrees), bodies: rng(R.bodies, R.bodies), xpFormula: rng(R.rankNeed, R.rankNeed + 1) },
  xpFormula: 'xpToReach(degree) = round(350 * (degree - 1)^1.75); degree 1 at 0 XP, max 33',
  xpSource: 'every positive point award in any game (addPts) counts as XP',
  bodies: G('BODIES').map(([name, colour], i) => ({ index: i, name, colour })),
  degrees: G('DEGREES').map(([name, line, body], i) => ({ degree: i + 1, name, line, body, bodyName: G('BODIES')[body][0], xpRequired: rankNeed(i + 1) })),
});

// ---------------------------------------------------------------- achievements
const ACH = G('ACH');
const achCond = (f) => { const s = fnText(f); let m;
  if ((m = s.match(/PROF\.(\w+) >= (\d+)/))) return { stat: 'PROF.' + m[1], op: '>=', value: +m[2] };
  if ((m = s.match(/\(BEST\.(\w+) \|\| 0\) >= (\d+)/))) return { stat: 'BEST.' + m[1], op: '>=', value: +m[2] };
  if ((m = s.match(/BEST\.rig > 0 && BEST\.rig < (\d+)/))) return { stat: 'BEST.rig', op: '<', value: +m[1], note: 'seconds, and > 0' };
  if ((m = s.match(/rankOf\(PROF\.xp\) >= (\d+)/))) return { stat: 'degree', op: '>=', value: +m[1] };
  return { raw: s }; };
counts.achievements = Object.keys(ACH).length;
write('achievements.json', {
  _source: rng(...R.ach),
  stats: 'PROF.* is the lifetime record (kills, bees, foes, games, rigs, honey, forged, eggs, xp); BEST.* are personal bests (wave, streak, rig = seconds to kill the Rig, slain)',
  achievements: Object.fromEntries(Object.entries(ACH).map(([k, [name, desc, f]]) => [k, { name, description: desc, condition: achCond(f), conditionSource: fnText(f) }])),
});

// ---------------------------------------------------------------- hit zones
write('hit_zones.json', {
  _source: { multipliers: rng(...R.body), boxes: rng(...R.boxes), eyeSlack: rng(R.eyeSlack, R.eyeSlack), entityHit: rng(...R.entityHit), fire: rng(...R.fire) },
  _units: { playerBoxes: 'metres, player frame (feet at origin, facing -z): [part, x0, y0, z0, x1, y1, z1]', monsterBoxes: 'x,z as multiples of the monster radius r, y as a fraction of its height h' },
  multipliers: G('BODY'), names: G('BODY_NAME'),
  rules: { weaponHeadOverride: 'a weapon with its own head multiplier (bolt 2.2) uses that instead of 2', eye: 'Rig eye hits use multiplier 1', armour: 'Rig body hits do no damage', shardRelic: 'every hit counts as head', defaultPart: 'chest if a hit carries no part', nonUpright: 'hound, wisp, bee: single box; hit above 0.78*h = head, else chest', crit: 'head and neck hits show as critical damage numbers' },
  playerBoxes: G('PLAYER_BOXES'), monsterBoxes: G('MOB_BOXES'), uprightMonsters: Object.keys(G('UPRIGHT')), boxSlack: G('EYE_SLACK'),
});

// ---------------------------------------------------------------- player
write('player.json', {
  _source: { walk: rng(R.walk, R.jump), movement: rng(...R.updateWalk), collision: rng(R.walkSolid, R.walkSolid + 9), hpMax: rng(R.hpMax, R.hpMax), regen: rng(R.regen, R.regen), takeDamage: rng(...R.takeDamage), respawn: rng(R.respawn, R.respawn), difficulty: rng(R.diff, R.diff), fire: rng(...R.fire), fov: rng(R.fov, R.fov), settings: rng(R.sceneDef, R.sceneDef) },
  _units: { speeds: 'metres/second', gravity: 'm/s^2', heights: 'metres', times: 'seconds', regenRate: 'hp/second' },
  health: { max: 100, maxWithTonic: 175, damageClampPerHit: 300, secondLifeHealth: 50, explosionSelfDamageFactor: 0.5 },
  regen: { delay: 6, rate: 9, delayWithAle: 3, rateWithAle: 20 },
  movement: { walkSpeed: 2.2, sprintSpeed: 5.0, speedMultiplierCap: 1.7, purplestoneMultiplier: 1.6, lagerMultiplier: 1.2, slowedMultiplier: 0.5, slowedSeconds: 3, acceleration: 'vel += (target - vel) * (1 - exp(-9 dt))', sprintToggleEndsAfterStill: 0.8, headBobRate: 3.6, headBobAmplitude: 0.022 },
  jump: { velocity: 5.4, velocityFormula: '5.4 * sqrt(jumpSetting), jumpSetting default 1', gravity: 15, stepOffHeight: 0.7, groundFollow: 'y += (ground - y) * (1 - exp(-12 dt))' },
  eyeHeight: 1.66, collisionRadiusVsTrees: 0.3, rigPushRadius: 2.2,
  aiming: { spreadMultiplier: 0.45, kickMultiplier: 0.7, fovDefault: 68, fovMin: 14, movingSpreadFormula: '1 + min(1, speed/4) * 0.6' },
  weaponSwap: { noFireAfterSwap: 0.3 },
  death: { respawnDelay: 3, respawnDelayAppliesTo: 'non-coop modes; in survival/boss you revive when the wave is cleared or the boss falls', perksLostOnDeath: true },
  difficulty: G('DIFF'), difficultyAppliesTo: 'damage from monsters (not from players or yourself)',
});

// ---------------------------------------------------------------- modes
write('modes.json', {
  _source: { modes: rng(...R.slots), info: rng(...R.modeInfo), roundCheck: rng(...R.roundCheck), pvpKill: rng(R.pvpKill, R.pvpKill), spawning: rng(...R.mobsSim) },
  modes: Object.fromEntries(Object.entries(G('MODES')).map(([k, n]) => [k, { name: n, title: G('MODE_INFO')[k]?.[0], description: G('MODE_INFO')[k]?.[1], players: G('MODE_INFO')[k]?.[2],
    coop: k === 'survival' || k === 'boss', withMonsters: ['survival', 'monsters', 'boss'].includes(k) }])),
  campaign: { name: G('MODE_INFO').campaign[0], description: G('MODE_INFO').campaign[1], players: G('MODE_INFO').campaign[2], runsAs: 'survival with GAME.story = true; see campaign.json' },
  killGoal: { default: 5, min: 1, max: 50, appliesTo: ['duel', 'monsters'] },
  slots: Object.fromEntries(G('SLOTS')),
  gunGame: { ladder: G('LADDER').map((k) => ({ weapon: k, name: GUNS[k].name })), win: 'rank reaches ladder length (11 kills)', noSwap: true, noShopsOrForge: true },
  respawnDelay: 3,
});

// ---------------------------------------------------------------- waves
write('waves.json', {
  _source: { waveList: rng(...R.waveList), storyList: rng(...R.storyList), spawner: rng(...R.mobsSim), mobSpawn: rng(...R.mobSpawn), bees: rng(...R.beesCome), bell: rng(R.bellRing, R.bellRing), relics: rng(...R.relicsFrame) },
  survival: {
    composition: {
      base: { count: 'round(3 + n*1.75)', each: [{ type: 'brute', if: 'n >= 3 && r < min(0.4, 0.15 + n*0.013)' }, { type: 'wisp', if: 'n >= 2 && r < 0.36' }, { type: 'shambler', else: true }], note: 'r is one uniform random per monster; first matching row wins' },
      hounds: { every: 5, count: 'min(12, 3 + n/5*2)', insertedAtRandom: true },
      bees: { count: 'min(6, 1 + floor(n/2))', insertedAtRandom: true },
      ruffians: { every: 5, count: 'min(3, n/5)', appended: true },
      rig: { every: 10, count: 1, appended: true },
      spawnOrder: 'the queue is popped from the end, so appended ruffians/rig come first',
    },
    timing: { firstWaveDelay: 100, lullBetweenWaves: 75, warningBefore: 20, bellShortensTo: 2.5, trickleInterval: 0.7, maxAliveFormula: '5 + min(7, wave)', globalMonsterCap: 22 },
    spawnPlacement: { ringRadius: '20..30 m around (4,2)', clampX: 33, clampZ: 41, minDistanceFromPlayers: 11, tries: 12, fortBreachOffset: '4..10 m outside a breach among the 4 nearest the player, +-4.5 m along', inTown: 'town spawn points' },
  },
  campaign: {
    composition: {
      count: 'round(4 + n*1.05)', note: 'per chapter c (0-based), r uniform; first row with r < threshold wins',
      pickTable: [[['shambler', 1]], [['shambler', 0.72], ['wisp', 1]], [['wisp', 0.3], ['shambler', 0.7], ['brute', 1]], [['shambler', 0.5], ['brute', 0.78], ['wisp', 1]]],
      bees: 'chapter 2 (index 1): 3, otherwise 1', extras: { 10: ['ruffian', 'ruffian'], 15: ['brute', 'brute', 'ruffian'], '18+': ['ruffian'] },
      hounds: { every: 5, count: 'min(10, 3 + n/5*2)' }, bosses: { 5: 'captain', 20: 'colonel', note: 'unshifted: spawned last' },
    },
    timing: { lullBetweenWaves: 'max(75, narration seconds + 1.5)', narrationGap: 0.4 },
  },
  boss: { rigAtStart: true, firstAddsAfter: 9, addInterval: 7, addWhileAliveBelow: 4, addPick: { brute: 0.18, shambler: 0.82 }, beesMax: 3 },
  monsters: { interval: 4, whileAliveBelow: 7, pick: ['shambler', 'shambler', 'shambler', 'wisp', 'brute', 'brute', 'shambler', 'hound'], beesMax: 3 },
  duelAndGunGame: { beesMax: 2 },
  bees: { interval: '5 + rand*4', firstAfterReset: 6 },
  speedScaling: 'speed * (1 + min(0.5, wave*0.02))',
  hpScaling: { default: '1 + wave*0.04', ruffian: '1 + wave/15', rig: '1 + 0.6*otherPlayers' },
});

// ---------------------------------------------------------------- campaign
const spots = SITE.spots.map((s) => ({ key: s.k, feet: s.f, southFeet: s.south || 0, name: s.name, verb: s.verb, digSeconds: s.secs, needs: fnText(s.need).replace(/^\(\) => /, ''), position: SITE.at(s.f, s.south || 0).map((v) => +v.toFixed(4)) }));
const SITE_REWARD = { node: { reveals: 'baseline' }, chain: { points: 50, number: null }, ouro: { number: 27, spawns: { hound: 3 } }, cap: { number: 33 }, pocket: { number: 36 }, wall: { number: 45, damageToDigger: 55, spawns: { brute: 1 } }, cross: {}, gold: { ending: true } };
spots.forEach((s) => { s.reward = SITE_REWARD[s.key]; });
counts.campaign_chapters = STORY.chapters.length;
write('campaign.json', {
  _source: { story: rng(...R.story), storyList: rng(...R.storyList), cleared: rng(...R.storyCleared), site: rng(...R.site), siteDone: rng(...R.siteDone), siteRule: rng(R.storySite, R.storySite), numbers: rng(R.storyNums, R.storyNums) },
  _units: { time: 'scene time of day (sceneSet.time, 0-24 hour clock)', feet: 'survey feet along the baseline (1 ft = 0.3048 m)', position: 'metres, world x,z', digSeconds: 'seconds' },
  totalWaves: 20, winningNumbers: [9, 15, 27, 36, 45],
  location: { waves1to10: 'Chapmanville (town)', waves11to20: 'Bentley Branch (the wood)', rule: 'a wave will not start until a player is at the right place' },
  chapters: STORY.chapters.map((c, i) => ({ index: i + 1, name: c.name, waves: [c.from, c.to], timeOfDay: c.time, weather: c.weather, boss: c.boss || null, bossWave: c.boss ? c.to : null, intro: c.intro.map(([title, text, secs]) => ({ title, text, seconds: secs })), bossSay: c.bossSay || null, won: c.won })),
  clues: Object.entries(STORY.clues).map(([w, [n, title, text]]) => ({ afterWave: +w, number: n, title, text })),
  survey: { datum: SITE.D, direction: SITE.u, feetToMetres: SITE.ft, positionFormula: '[D.x + u.x*f*ft, D.z + u.z*f*ft + south*ft]', useRadius: 1.7, cancelIfFartherThan: 2.2, stakesAtFeet: [0, 8, 27, 33, 36, 45], digSites: spots },
});

fs.writeFileSync(path.join(__dirname, '_counts.json'), JSON.stringify({ counts, ranges: R }, null, 1));
console.log(JSON.stringify(counts));
