// Decode EXT_meshopt_compression / KHR_mesh_quantization so Unreal's glTF importer can read a file.
// Usage: node tools/gltf/decompress.mjs in.glb out.glb   (needs @gltf-transform/* and meshoptimizer on NODE_PATH)
import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import { dequantize } from '@gltf-transform/functions';
import { MeshoptDecoder } from 'meshoptimizer';

const [input, output] = process.argv.slice(2);
await MeshoptDecoder.ready;
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({ 'meshopt.decoder': MeshoptDecoder });
const doc = await io.read(input);
for (const ext of doc.getRoot().listExtensionsUsed()) {
  if (ext.extensionName === 'EXT_meshopt_compression') ext.dispose();
}
await doc.transform(dequantize());
for (const ext of doc.getRoot().listExtensionsUsed()) {
  if (ext.extensionName === 'KHR_mesh_quantization') ext.dispose();
}
await io.write(output, doc);
console.log(`decompressed ${input} -> ${output}`);
