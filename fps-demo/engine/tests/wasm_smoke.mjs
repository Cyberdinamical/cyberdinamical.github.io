// Smoke test for the WebAssembly build: run with `node tests/wasm_smoke.mjs`.
// It replays the same scripted 40 s run as the "Replay" check in movement_tests.cpp,
// so the position printed here can be compared with the native build.
import createSim from '../../web/sim.js';

const sim = await createSim();
sim._sim_reset();
sim._sim_teleport_to_spawn(8);

const f = Math.fround;
let seed = 12345;
let moveX = 0, moveY = 0, buttons = 0, yaw = f(Math.PI);
for (let tick = 0; tick < 60 * 40; tick++) {
	if (tick % 20 === 0) {
		seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
		const r = seed >>> 8;
		moveX = (r % 3) - 1;
		moveY = ((r >>> 2) % 3) - 1;
		buttons = ((r >>> 4) % 4 === 0 ? 1 : 0) | ((r >>> 6) % 2 === 0 ? 2 : 0) | ((r >>> 7) % 5 === 0 ? 4 : 0);
		yaw = f(yaw + f(f(((r >>> 10) % 200) - 100) * f(0.01)));
	}
	sim._sim_step(moveX, moveY, yaw, buttons);
}

const p = sim._sim_player_state() >> 2;
const [x, y, z] = sim.HEAPF32.subarray(p, p + 3);
console.log(`final position ${x.toFixed(4)}, ${y.toFixed(4)}, ${z.toFixed(4)}`);
if (![x, y, z].every(Number.isFinite)) process.exit(1);
