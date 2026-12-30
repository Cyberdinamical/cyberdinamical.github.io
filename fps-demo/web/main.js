// Browser front end for the movement demo.
//
// Everything that decides how the player moves lives in the C++ simulation
// (../engine), compiled to WebAssembly. This file is only the "platform" and
// "view" layers: it reads keyboard and mouse, feeds one input command per
// fixed step into the simulation, and draws the result with three.js.

import * as THREE from './lib/three.module.js';
import createSim from './sim.js';

const $ = (id) => document.getElementById(id);

// ---- Simulation bindings -------------------------------------------------------------------

const BUTTON_JUMP = 1, BUTTON_SPRINT = 2, BUTTON_CROUCH = 4, BUTTON_WALK = 8;
const KIND_STATIC = 0, KIND_KINEMATIC = 1, KIND_DYNAMIC = 2, KIND_DECOR = 3;
const STATE_NAMES = ['Idle', 'Slow walk', 'Jog', 'Sprint', 'Crouch', 'In air', 'Sliding'];
const PLAYER_FLOATS = 22;

// Indices into the player state array returned by sim_player_state
const P = { X: 0, Y: 1, Z: 2, VX: 3, VY: 4, VZ: 5, EYE: 6, STANCE: 7, STAMINA: 8, GROUND: 9, STATE: 10, SPEED: 11, NX: 12, NY: 13, NZ: 14, IMPACT: 15, CROUCHED: 16, SPRINT: 17, BLOCKED: 18, TICK: 19, HEIGHT: 20, RADIUS: 21 };

let sim;			// the WebAssembly module
let timeStep = 1 / 60;

function readFloats(pointer, count, out) {
	const heap = sim.HEAPF32;
	const base = pointer >> 2;
	for (let i = 0; i < count; i++) out[i] = heap[base + i];
	return out;
}

// ---- Settings that belong to the view, not the simulation ----------------------------------

const VIEW_DEFAULTS = { sensitivity: 1.0, fov: 80, headBob: 1, thirdPerson: 0, debug: 0 };
const view = { ...VIEW_DEFAULTS };
const STORAGE_KEY = 'fps-demo.tuning.v1';

function loadStored() {
	try {
		return JSON.parse(localStorage.getItem(STORAGE_KEY)) || {};
	} catch {
		return {};
	}
}

function saveStored() {
	const movement = {};
	for (const param of params) {
		const value = sim._sim_param_get(param.index);
		if (Math.abs(value - param.def) > 1e-6) movement[param.name] = value;
	}
	try {
		localStorage.setItem(STORAGE_KEY, JSON.stringify({ movement, view }));
	} catch {
		// Private browsing: tuning simply is not remembered
	}
}

// ---- Renderer and scene --------------------------------------------------------------------

const canvas = $('view');
let renderer, scene, camera;
const boxes = [];				// { mesh, kind }
const movingBoxes = [];			// indices of boxes whose transform changes
const followLabels = [];		// labels attached to moving boxes
let boxCount = 0;
let transformsPrev, transformsCur;
let capsule, velocityArrow, normalArrow;

const AREA_COLORS = [0x8b9099, 0xf2c14e, 0x6c8ebf, 0x82b366, 0x9673a6, 0xd79b00, 0x5fa8a0, 0xb85450, 0xa0703c];

function makeGridTexture() {
	// One tile is 5 m: thin lines every metre, a heavier line around the tile
	const size = 512;
	const c = document.createElement('canvas');
	c.width = c.height = size;
	const g = c.getContext('2d');
	g.fillStyle = '#ffffff';
	g.fillRect(0, 0, size, size);
	g.strokeStyle = 'rgba(0,0,0,0.16)';
	g.lineWidth = 2;
	for (let i = 1; i < 5; i++) {
		const p = Math.round((i * size) / 5);
		g.beginPath(); g.moveTo(p, 0); g.lineTo(p, size); g.stroke();
		g.beginPath(); g.moveTo(0, p); g.lineTo(size, p); g.stroke();
	}
	g.strokeStyle = 'rgba(0,0,0,0.42)';
	g.lineWidth = 6;
	g.strokeRect(0, 0, size, size);
	const texture = new THREE.CanvasTexture(c);
	texture.wrapS = texture.wrapT = THREE.RepeatWrapping;
	texture.colorSpace = THREE.SRGBColorSpace;
	texture.anisotropy = 8;
	return texture;
}

function makeBoxGeometry(hx, hy, hz) {
	// Texture coordinates in metres, so the grid has the same scale on every surface
	const geometry = new THREE.BoxGeometry(2 * hx, 2 * hy, 2 * hz);
	const uv = geometry.attributes.uv;
	const faceSize = [[2 * hz, 2 * hy], [2 * hz, 2 * hy], [2 * hx, 2 * hz], [2 * hx, 2 * hz], [2 * hx, 2 * hy], [2 * hx, 2 * hy]];
	for (let face = 0; face < 6; face++)
		for (let v = 0; v < 4; v++) {
			const i = face * 4 + v;
			uv.setXY(i, (uv.getX(i) * faceSize[face][0]) / 5, (uv.getY(i) * faceSize[face][1]) / 5);
		}
	return geometry;
}

function makeLabel(text, title) {
	const fontSize = title ? 64 : 44;
	const c = document.createElement('canvas');
	const g = c.getContext('2d');
	const font = `600 ${fontSize}px system-ui, "Segoe UI", sans-serif`;
	g.font = font;
	const width = Math.ceil(g.measureText(text).width) + 36;
	const height = fontSize + 28;
	c.width = width;
	c.height = height;
	g.font = font;
	g.fillStyle = title ? 'rgba(16,19,24,0.86)' : 'rgba(16,19,24,0.66)';
	g.beginPath();
	g.roundRect(0, 0, width, height, 14);
	g.fill();
	g.fillStyle = title ? '#f2c14e' : '#ffffff';
	g.textBaseline = 'middle';
	g.fillText(text, 18, height / 2 + 2);
	const texture = new THREE.CanvasTexture(c);
	texture.colorSpace = THREE.SRGBColorSpace;
	const sprite = new THREE.Sprite(new THREE.SpriteMaterial({ map: texture, transparent: true, depthWrite: false }));
	const worldHeight = title ? 0.95 : 0.42;
	sprite.scale.set((worldHeight * width) / height, worldHeight, 1);
	return sprite;
}

function initGraphics() {
	renderer = new THREE.WebGLRenderer({ canvas, antialias: true, powerPreference: 'high-performance' });
	renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
	renderer.setSize(window.innerWidth, window.innerHeight, false);

	scene = new THREE.Scene();
	scene.background = new THREE.Color(0xc4d2e0);
	scene.fog = new THREE.Fog(0xc4d2e0, 60, 190);

	camera = new THREE.PerspectiveCamera(view.fov, window.innerWidth / window.innerHeight, 0.05, 400);
	camera.rotation.order = 'YXZ';

	scene.add(new THREE.HemisphereLight(0xffffff, 0x7c8494, 1.5));
	const sun = new THREE.DirectionalLight(0xfff4e0, 2.2);
	sun.position.set(40, 80, 25);
	scene.add(sun);

	window.addEventListener('resize', () => {
		renderer.setSize(window.innerWidth, window.innerHeight, false);
		camera.aspect = window.innerWidth / window.innerHeight;
		camera.updateProjectionMatrix();
	});
}

function buildLevel() {
	const grid = makeGridTexture();
	boxCount = sim._sim_box_count();
	const desc = readFloats(sim._sim_box_desc(), boxCount * 6, new Float32Array(boxCount * 6));
	transformsCur = readFloats(sim._sim_box_transforms(), boxCount * 7, new Float32Array(boxCount * 7));
	transformsPrev = transformsCur.slice();

	const gray = new THREE.Color(0xb9bec6);
	for (let i = 0; i < boxCount; i++) {
		const kind = desc[i * 6], area = desc[i * 6 + 1];
		const hx = desc[i * 6 + 2], hy = desc[i * 6 + 3], hz = desc[i * 6 + 4];
		const color = new THREE.Color(AREA_COLORS[area] ?? AREA_COLORS[0]);
		let material;
		if (kind === KIND_DECOR) {
			material = new THREE.MeshBasicMaterial({ color });
		} else {
			if (kind === KIND_STATIC) color.lerp(gray, area === 0 ? 0 : 0.45);
			material = new THREE.MeshStandardMaterial({ color, map: grid, roughness: 0.92, metalness: 0 });
		}
		const mesh = new THREE.Mesh(makeBoxGeometry(hx, hy, hz), material);
		const t = i * 7;
		mesh.position.set(transformsCur[t], transformsCur[t + 1], transformsCur[t + 2]);
		mesh.quaternion.set(transformsCur[t + 3], transformsCur[t + 4], transformsCur[t + 5], transformsCur[t + 6]);
		scene.add(mesh);
		boxes.push({ mesh, kind });
		if (kind === KIND_KINEMATIC || kind === KIND_DYNAMIC) movingBoxes.push(i);
	}

	const labelCount = sim._sim_label_count();
	const position = new Float32Array(3);
	for (let i = 0; i < labelCount; i++) {
		const sprite = makeLabel(sim.UTF8ToString(sim._sim_label_text(i)), sim._sim_label_is_title(i) === 1);
		readFloats(sim._sim_label_pos(i), 3, position);
		sprite.position.set(position[0], position[1], position[2]);
		scene.add(sprite);
		const box = sim._sim_label_box(i);
		if (box >= 0) {
			// This label floats above a box that moves
			followLabels.push({ sprite, mesh: boxes[box].mesh, offset: sprite.position.clone() });
			sprite.position.add(boxes[box].mesh.position);
		}
	}

	// Debug helpers
	capsule = new THREE.Mesh(new THREE.CapsuleGeometry(0.3, 1.2, 6, 16), new THREE.MeshStandardMaterial({ color: 0xf2c14e, transparent: true, opacity: 0.55, roughness: 0.6 }));
	capsule.visible = false;
	scene.add(capsule);
	velocityArrow = new THREE.ArrowHelper(new THREE.Vector3(0, 0, -1), new THREE.Vector3(), 1, 0x2e86de, 0.25, 0.14);
	normalArrow = new THREE.ArrowHelper(new THREE.Vector3(0, 1, 0), new THREE.Vector3(), 1, 0x27ae60, 0.2, 0.12);
	velocityArrow.visible = normalArrow.visible = false;
	scene.add(velocityArrow, normalArrow);
}

let capsuleHeight = 0, capsuleRadius = 0;
function updateCapsuleGeometry(height, radius) {
	if (height === capsuleHeight && radius === capsuleRadius) return;
	capsuleHeight = height;
	capsuleRadius = radius;
	capsule.geometry.dispose();
	capsule.geometry = new THREE.CapsuleGeometry(radius, Math.max(height - 2 * radius, 0.01), 6, 16);
}

// ---- Input ---------------------------------------------------------------------------------

const keys = new Set();
let yaw = 0, pitch = 0;
let pendingTeleport = -1;
let locked = false;

function currentCommand() {
	let moveX = 0, moveY = 0, buttons = 0;
	if (keys.has('KeyW') || keys.has('ArrowUp')) moveY += 1;
	if (keys.has('KeyS') || keys.has('ArrowDown')) moveY -= 1;
	if (keys.has('KeyD') || keys.has('ArrowRight')) moveX += 1;
	if (keys.has('KeyA') || keys.has('ArrowLeft')) moveX -= 1;
	if (keys.has('Space')) buttons |= BUTTON_JUMP;
	if (keys.has('ShiftLeft') || keys.has('ShiftRight')) buttons |= BUTTON_SPRINT;
	if (keys.has('KeyC')) buttons |= BUTTON_CROUCH;
	if (keys.has('KeyX')) buttons |= BUTTON_WALK;
	const teleport = pendingTeleport;
	pendingTeleport = -1;
	return { moveX, moveY, yaw, pitch, buttons, teleport };
}

function initInput() {
	document.addEventListener('keydown', (event) => {
		if (!locked) return;
		if (event.code === 'Space' || event.code === 'Tab' || event.code.startsWith('Arrow')) event.preventDefault();
		if (event.repeat) return;
		keys.add(event.code);

		if (event.code.startsWith('Digit')) {
			const digit = Number(event.code.slice(5));
			if (digit < sim._sim_spawn_count()) pendingTeleport = digit;
		} else if (event.code === 'KeyT') {
			view.thirdPerson = view.thirdPerson ? 0 : 1;
			toast(view.thirdPerson ? 'Third person view' : 'First person view');
			syncViewRows();
		} else if (event.code === 'KeyG') {
			view.debug = view.debug ? 0 : 1;
			toast(view.debug ? 'Debug arrows on: blue is velocity, green is the ground normal' : 'Debug arrows off');
			syncViewRows();
		} else if (event.code === 'KeyB') {
			view.headBob = view.headBob ? 0 : 1;
			toast(view.headBob ? 'Head bob on' : 'Head bob off');
			syncViewRows();
		} else if (event.code === 'KeyR') {
			toggleRecording();
		} else if (event.code === 'KeyP') {
			startPlayback();
		}
	});
	document.addEventListener('keyup', (event) => keys.delete(event.code));
	window.addEventListener('blur', () => keys.clear());

	document.addEventListener('mousemove', (event) => {
		if (!locked || playback) return;
		const scale = 0.0022 * view.sensitivity;
		yaw -= event.movementX * scale;
		pitch -= event.movementY * scale;
		const limit = Math.PI / 2 - 0.01;
		pitch = Math.max(-limit, Math.min(limit, pitch));
	});

	document.addEventListener('pointerlockchange', () => {
		locked = document.pointerLockElement === canvas;
		keys.clear();
		$('pause').classList.toggle('hidden', locked);
		for (const id of ['hud', 'crosshair', 'stamina']) $(id).hidden = !locked;
		if (locked) lastFrame = performance.now();
	});

	const lock = async () => {
		try {
			// Raw mouse input where the browser supports it, so the system's mouse acceleration stays out of aiming
			await canvas.requestPointerLock({ unadjustedMovement: true });
		} catch {
			try {
				await canvas.requestPointerLock();
			} catch (error) {
				$('status').textContent = 'The browser did not allow mouse capture. Click Play again.';
			}
		}
	};
	$('play').addEventListener('click', lock);
	canvas.addEventListener('click', () => { if (!locked) lock(); });
}

// ---- Recording and playback ----------------------------------------------------------------
// A recording is the list of input commands, one per fixed step, from a freshly reset level.
// Playing it back feeds the same commands into a freshly reset level, which must end in
// exactly the same place.

let recording = null;			// commands being captured
let lastRecording = null;		// { commands, end: [x, y, z] }
let playback = null;			// { commands, index }

function resetWorld() {
	sim._sim_reset();
	readFloats(sim._sim_player_state(), PLAYER_FLOATS, playerCur);
	playerPrev.set(playerCur);
	readFloats(sim._sim_box_transforms(), boxCount * 7, transformsCur);
	transformsPrev.set(transformsCur);
	accumulator = 0;
	smoothedY = playerCur[P.Y];
}

function toggleRecording() {
	if (playback) return;
	if (!recording) {
		resetWorld();
		yaw = pitch = 0;
		recording = [];
		toast('Recording from the start. Press R again to stop.');
	} else {
		lastRecording = { commands: recording, end: [playerCur[P.X], playerCur[P.Y], playerCur[P.Z]] };
		recording = null;
		toast(`Recorded ${(lastRecording.commands.length * timeStep).toFixed(1)} s. Press P to play it back.`);
	}
}

function startPlayback() {
	if (recording || playback) return;
	if (!lastRecording) {
		toast('Nothing recorded yet. Press R to record a run first.');
		return;
	}
	resetWorld();
	playback = { commands: lastRecording.commands, index: 0 };
}

function finishPlayback() {
	const end = lastRecording.end;
	const error = Math.hypot(playerCur[P.X] - end[0], playerCur[P.Y] - end[1], playerCur[P.Z] - end[2]);
	playback = null;
	toast(error < 0.001 ? 'Playback finished at exactly the recorded position.' : `Playback ended ${error.toFixed(3)} m from the recorded position.`, 5000);
}

// ---- Fixed step loop -----------------------------------------------------------------------

const playerPrev = new Float32Array(PLAYER_FLOATS);
const playerCur = new Float32Array(PLAYER_FLOATS);
let accumulator = 0;
let lastFrame = 0;
let frameMs = 16.7;

// Camera feel state (view only: none of this feeds back into the simulation)
let smoothedY = 0;
let dip = 0, dipVelocity = 0;
let bobPhase = 0, bobAmount = 0;

function stepOnce() {
	let command;
	if (playback) {
		command = playback.commands[playback.index++];
		yaw = command.yaw;
		pitch = command.pitch;
	} else {
		command = currentCommand();
		if (recording) recording.push(command);
	}

	if (command.teleport >= 0) {
		sim._sim_teleport_to_spawn(command.teleport);
		if (!playback) {
			yaw = sim._sim_spawn_yaw(command.teleport);
			pitch = 0;
			command.yaw = yaw;
			command.pitch = 0;
			toast(sim.UTF8ToString(sim._sim_spawn_name(command.teleport)));
		}
	}

	playerPrev.set(playerCur);
	transformsPrev.set(transformsCur);
	sim._sim_step(command.moveX, command.moveY, command.yaw, command.buttons);
	readFloats(sim._sim_player_state(), PLAYER_FLOATS, playerCur);
	readFloats(sim._sim_box_transforms(), boxCount * 7, transformsCur);

	if (command.teleport >= 0) {
		playerPrev.set(playerCur);
		smoothedY = playerCur[P.Y];
	}

	// Landing: kick the camera down in proportion to the impact
	const impact = playerCur[P.IMPACT];
	if (impact > 1.5) dipVelocity -= Math.min(impact, 9) * 0.32;

	// Head bob advances with distance covered on the ground, so it follows stride length
	if (playerCur[P.GROUND] > 0.5) {
		const speed = playerCur[P.SPEED];
		const stride = 0.55 + 0.11 * speed;				// metres per step: longer strides when faster
		bobPhase += (speed * timeStep) / stride;
	}

	if (playback && playback.index >= playback.commands.length) finishPlayback();
}

const lerp = (a, b, t) => a + (b - a) * t;
const qa = new THREE.Quaternion(), qb = new THREE.Quaternion();
const tmp = new THREE.Vector3();

function frame(now) {
	requestAnimationFrame(frame);
	const dt = Math.min((now - lastFrame) / 1000, 0.25);
	lastFrame = now;
	frameMs = lerp(frameMs, dt * 1000, 0.05);

	if (locked) {
		accumulator += dt;
		while (accumulator >= timeStep) {
			stepOnce();
			accumulator -= timeStep;
		}
	}
	const alpha = locked ? accumulator / timeStep : 1;

	// Moving boxes, blended between the last two physics steps
	for (const i of movingBoxes) {
		const t = i * 7, mesh = boxes[i].mesh;
		mesh.position.set(lerp(transformsPrev[t], transformsCur[t], alpha), lerp(transformsPrev[t + 1], transformsCur[t + 1], alpha), lerp(transformsPrev[t + 2], transformsCur[t + 2], alpha));
		qa.set(transformsPrev[t + 3], transformsPrev[t + 4], transformsPrev[t + 5], transformsPrev[t + 6]);
		qb.set(transformsCur[t + 3], transformsCur[t + 4], transformsCur[t + 5], transformsCur[t + 6]);
		mesh.quaternion.slerpQuaternions(qa, qb, alpha);
	}


	// Player, blended the same way so motion is smooth at any frame rate
	const x = lerp(playerPrev[P.X], playerCur[P.X], alpha);
	const y = lerp(playerPrev[P.Y], playerCur[P.Y], alpha);
	const z = lerp(playerPrev[P.Z], playerCur[P.Z], alpha);
	const eye = lerp(playerPrev[P.EYE], playerCur[P.EYE], alpha);
	const grounded = playerCur[P.GROUND] > 0.5;

	// Stairs move the feet up in jumps; the camera eases over them instead of snapping
	const gap = y - smoothedY;
	if (!grounded || Math.abs(gap) > 0.7) smoothedY = y;
	else smoothedY += gap * (1 - Math.exp(-dt * 16));

	// Landing dip: a damped spring
	dipVelocity += (-180 * dip - 22 * dipVelocity) * dt;
	dip = Math.max(-0.28, Math.min(0.05, dip + dipVelocity * dt));

	// Head bob: subtle, scaled by speed, faded out when standing or airborne
	const speed = lerp(playerPrev[P.SPEED], playerCur[P.SPEED], alpha);
	const bobTarget = view.headBob && grounded ? Math.min(speed / 3.8, 1.7) : 0;
	bobAmount += (bobTarget - bobAmount) * (1 - Math.exp(-dt * 8));
	const bobY = Math.sin(bobPhase * 2 * Math.PI) * 0.018 * bobAmount;
	const bobSide = Math.sin(bobPhase * Math.PI) * 0.012 * bobAmount;

	const sinYaw = Math.sin(yaw), cosYaw = Math.cos(yaw);
	camera.rotation.set(pitch, yaw, 0);
	camera.position.set(x + cosYaw * bobSide, smoothedY + eye + dip + bobY, z - sinYaw * bobSide);
	if (camera.fov !== view.fov) {
		camera.fov = view.fov;
		camera.updateProjectionMatrix();
	}

	const third = view.thirdPerson === 1;
	if (third) {
		// Pull the camera back along the view direction
		tmp.set(0, 0, 1).applyEuler(camera.rotation).multiplyScalar(4.5);
		camera.position.add(tmp);
		camera.position.y = Math.max(camera.position.y + 0.4, 0.2);
	}
	capsule.visible = third;
	if (third) {
		const height = playerCur[P.HEIGHT];
		updateCapsuleGeometry(height, playerCur[P.RADIUS]);
		capsule.position.set(x, y + height / 2, z);
	}

	const debug = view.debug === 1;
	velocityArrow.visible = debug && speed > 0.05;
	normalArrow.visible = debug && grounded;
	if (debug) {
		tmp.set(playerCur[P.VX], playerCur[P.VY], playerCur[P.VZ]);
		const length = tmp.length();
		if (length > 0.05) {
			velocityArrow.position.set(x, y + 0.9, z);
			velocityArrow.setDirection(tmp.divideScalar(length));
			velocityArrow.setLength(Math.max(length * 0.4, 0.3), 0.25, 0.14);
		}
		normalArrow.position.set(x, y + 0.02, z);
		normalArrow.setDirection(tmp.set(playerCur[P.NX], playerCur[P.NY], playerCur[P.NZ]).normalize());
		normalArrow.setLength(1.0, 0.2, 0.12);
	}

	// Labels on moving boxes follow them, and get out of the way when the camera is right next to them
	for (const label of followLabels) {
		label.sprite.position.copy(label.mesh.position).add(label.offset);
		label.sprite.visible = label.sprite.position.distanceToSquared(camera.position) > 9;
	}

	renderer.render(scene, camera);
	if (locked) updateHud();
}

// ---- Readout -------------------------------------------------------------------------------

let hudTimer = 0;
function updateHud() {
	// Ten times a second is plenty for text
	const now = performance.now();
	if (now - hudTimer < 100) return;
	hudTimer = now;

	const s = playerCur;
	$('hud-speed').textContent = s[P.SPEED].toFixed(2);
	$('hud-state').textContent = STATE_NAMES[s[P.STATE]] ?? '';
	if (s[P.GROUND] > 0.5) {
		const slope = (Math.acos(Math.min(Math.max(s[P.NY], -1), 1)) * 180) / Math.PI;
		$('hud-ground').textContent = `on ground, slope ${slope.toFixed(0)}°`;
	} else {
		$('hud-ground').textContent = 'in air';
	}
	$('hud-stance').textContent = s[P.BLOCKED] > 0.5 ? 'crouched (no room to stand)' : s[P.CROUCHED] > 0.5 ? 'crouched' : 'standing';
	$('hud-pos').textContent = `${s[P.X].toFixed(2)}, ${s[P.Y].toFixed(2)}, ${s[P.Z].toFixed(2)}`;
	$('hud-vert').textContent = `${s[P.VY].toFixed(2)} m/s`;
	$('hud-frame').textContent = `${frameMs.toFixed(1)} ms (${Math.round(1000 / frameMs)} fps), physics 60 Hz`;
	$('stamina-fill').style.transform = `scaleX(${s[P.STAMINA].toFixed(3)})`;
	$('stamina-fill').style.background = s[P.SPRINT] > 0.5 ? '#ff9f43' : '#f2c14e';

	const rec = $('rec');
	if (recording) {
		rec.innerHTML = `<b>● REC</b> ${(recording.length * timeStep).toFixed(1)} s`;
		rec.classList.add('on');
	} else if (playback) {
		rec.textContent = `▶ Playback ${(playback.index * timeStep).toFixed(1)} / ${(playback.commands.length * timeStep).toFixed(1)} s`;
		rec.classList.add('on');
	} else {
		rec.classList.remove('on');
	}
}

let toastTimer = 0;
function toast(text, duration = 2200) {
	const element = $('toast');
	element.textContent = text;
	element.classList.add('show');
	clearTimeout(toastTimer);
	toastTimer = setTimeout(() => element.classList.remove('show'), duration);
}

// ---- Tuning panel --------------------------------------------------------------------------

const params = [];
const viewRows = [];

function addRow(container, { label, unit, min, max, step, def, get, set }) {
	const row = document.createElement('div');
	row.className = 'row';
	const title = document.createElement('label');
	const name = document.createElement('span');
	name.textContent = label;
	const unitText = document.createElement('em');
	unitText.textContent = unit;
	title.append(name, unitText);
	const slider = document.createElement('input');
	slider.type = 'range';
	const number = document.createElement('input');
	number.type = 'number';
	for (const input of [slider, number]) {
		input.min = min;
		input.max = max;
		input.step = step;
	}
	const sync = () => {
		const value = get();
		slider.value = value;
		number.value = Number(value.toFixed(3));
		row.classList.toggle('changed', Math.abs(value - def) > 1e-6);
	};
	const apply = (text) => {
		const value = Number(text);
		if (!Number.isFinite(value)) return;
		set(Math.min(Math.max(value, min), max));
		sync();
		saveStored();
	};
	slider.addEventListener('input', () => apply(slider.value));
	number.addEventListener('change', () => apply(number.value));
	row.append(title, slider, number);
	container.append(row);
	sync();
	return sync;
}

function addCheck(container, label, key) {
	const row = document.createElement('label');
	row.className = 'check';
	const box = document.createElement('input');
	box.type = 'checkbox';
	box.addEventListener('change', () => {
		view[key] = box.checked ? 1 : 0;
		saveStored();
	});
	row.append(box, label);
	container.append(row);
	return () => { box.checked = view[key] === 1; };
}

function syncViewRows() {
	for (const sync of viewRows) sync();
	saveStored();
}

function buildTuning() {
	const stored = loadStored();
	Object.assign(view, VIEW_DEFAULTS, stored.view || {});

	const viewContainer = $('view-rows');
	viewRows.push(addRow(viewContainer, { label: 'Mouse sensitivity', unit: 'x', min: 0.2, max: 4, step: 0.05, def: VIEW_DEFAULTS.sensitivity, get: () => view.sensitivity, set: (v) => { view.sensitivity = v; } }));
	viewRows.push(addRow(viewContainer, { label: 'Field of view', unit: 'deg', min: 50, max: 110, step: 1, def: VIEW_DEFAULTS.fov, get: () => view.fov, set: (v) => { view.fov = v; } }));
	viewRows.push(addCheck(viewContainer, 'Head bob', 'headBob'));
	viewRows.push(addCheck(viewContainer, 'Third person view', 'thirdPerson'));
	viewRows.push(addCheck(viewContainer, 'Debug arrows', 'debug'));
	for (const sync of viewRows) sync();

	const container = $('param-rows');
	const count = sim._sim_param_count();
	for (let index = 0; index < count; index++) {
		const param = {
			index,
			name: sim.UTF8ToString(sim._sim_param_name(index)),
			label: sim.UTF8ToString(sim._sim_param_label(index)),
			unit: sim.UTF8ToString(sim._sim_param_unit(index)).replace('m/s2', 'm/s²'),
			def: sim._sim_param_default(index),
			min: sim._sim_param_min(index),
			max: sim._sim_param_max(index),
		};
		if (stored.movement && Number.isFinite(stored.movement[param.name])) sim._sim_param_set(index, stored.movement[param.name]);
		const range = param.max - param.min;
		param.sync = addRow(container, {
			label: param.label, unit: param.unit, min: param.min, max: param.max, def: param.def,
			step: range > 500 ? 10 : range > 20 ? 0.5 : range > 5 ? 0.1 : 0.01,
			get: () => sim._sim_param_get(index),
			set: (v) => sim._sim_param_set(index, v),
		});
		params.push(param);
	}

	$('tune-reset').addEventListener('click', () => {
		for (const param of params) {
			sim._sim_param_set(param.index, param.def);
			param.sync();
		}
		Object.assign(view, VIEW_DEFAULTS);
		syncViewRows();
	});

	$('tune-save').addEventListener('click', () => {
		const values = {};
		for (const param of params) values[param.name] = Number(sim._sim_param_get(param.index).toFixed(4));
		const blob = new Blob([JSON.stringify({ movement: values, view }, null, 2) + '\n'], { type: 'application/json' });
		const link = document.createElement('a');
		link.href = URL.createObjectURL(blob);
		link.download = 'movement-tuning.json';
		link.click();
		URL.revokeObjectURL(link.href);
	});

	$('world-reset').addEventListener('click', () => {
		recording = null;
		playback = null;
		resetWorld();
		yaw = pitch = 0;
	});
}

// ---- Start ---------------------------------------------------------------------------------

async function start() {
	try {
		initGraphics();
	} catch (error) {
		$('play').textContent = 'Cannot start';
		$('status').textContent = 'This browser could not start WebGL, which the demo needs to draw.';
		return;
	}

	try {
		sim = await createSim();
	} catch (error) {
		console.error(error);
		$('play').textContent = 'Cannot start';
		$('status').textContent = 'The physics module failed to load. Reload the page to try again.';
		return;
	}

	sim._sim_reset();
	timeStep = sim._sim_time_step();
	buildTuning();
	buildLevel();
	readFloats(sim._sim_player_state(), PLAYER_FLOATS, playerCur);
	playerPrev.set(playerCur);
	initInput();

	// Small hook for automated checks and for poking at the simulation from the console
	window.fpsDemo = { sim, view, state: playerCur, P };

	$('play').disabled = false;
	$('play').textContent = 'Click to play';
	lastFrame = performance.now();
	requestAnimationFrame(frame);
}

start();
