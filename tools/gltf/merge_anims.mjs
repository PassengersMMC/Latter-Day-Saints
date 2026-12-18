// Copy every animation from an animation-only glTF onto a skinned glTF, matching target nodes by name.
// Usage: node merge_anims.mjs body.glb anims.glb out.glb
import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';

const [bodyPath, animPath, outPath] = process.argv.slice(2);
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS);
const body = await io.read(bodyPath);
const anims = await io.read(animPath);

const byName = new Map(body.getRoot().listNodes().map((n) => [n.getName(), n]));
const buffer = body.getRoot().listBuffers()[0];
let clips = 0, channels = 0, missing = new Set();

for (const src of anims.getRoot().listAnimations()) {
  const dst = body.createAnimation(src.getName());
  for (const ch of src.listChannels()) {
    const node = byName.get(ch.getTargetNode()?.getName());
    if (!node) { missing.add(ch.getTargetNode()?.getName()); continue; }
    const s = ch.getSampler();
    const copy = (acc) => body.createAccessor()
      .setType(acc.getType()).setArray(acc.getArray().slice()).setBuffer(buffer);
    const sampler = body.createAnimationSampler()
      .setInput(copy(s.getInput())).setOutput(copy(s.getOutput())).setInterpolation(s.getInterpolation());
    dst.addSampler(sampler).addChannel(
      body.createAnimationChannel().setTargetNode(node).setTargetPath(ch.getTargetPath()).setSampler(sampler));
    channels++;
  }
  clips++;
}
await io.write(outPath, body);
console.log(`merged ${clips} clips, ${channels} channels into ${outPath}; unmatched nodes: ${[...missing].join(', ') || 'none'}`);
