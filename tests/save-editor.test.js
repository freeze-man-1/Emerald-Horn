// node tests/save-editor.test.js SAMPLES : saves packed by the original game must
// come out of the editor's code unchanged. Make the samples with verify_save.
const fs = require('fs'), path = require('path');
const page = fs.readFileSync(path.join(__dirname, '../tools/save-editor.html'), 'utf8');
const core = page.match(/<script id="core">([\s\S]*?)<\/script>/)[1];
const { pack, unpack, SAVE_SIZE, files, seal } = new Function(core + '; return { pack, unpack, SAVE_SIZE, files, seal };')();
const samples = fs.readFileSync(process.argv[2]); let count = 0, wrong = 0;
for (let at = 0; at < samples.length; at += SAVE_SIZE, count++) {
  const bytes = samples.subarray(at, at + SAVE_SIZE), save = unpack(bytes);
  if (!save.good || Buffer.compare(Buffer.from(pack(save)), bytes)) wrong++;
}
console.log(`${count} saves, ${wrong} wrong`);
if (process.argv[3]) {                                              // a real backup memory: checksums must agree
  const memory = new Uint8Array(fs.readFileSync(process.argv[3]));
  for (const f of files(memory)) { const copy = memory.slice(); seal(copy, f); console.log(f.name, f.size, Buffer.compare(copy, memory) ? 'CHECKSUM DIFFERS' : 'checksum right'); }
}
process.exit(wrong ? 1 : 0);
