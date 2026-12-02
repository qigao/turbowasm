function run({ memory, buffer_address, buffer_capacity, uppercase }) {
  const original = "C11 module in a browser.";
  const input = new TextEncoder().encode(original);
  if (input.length > buffer_capacity()) throw new RangeError("Input exceeds the Wasm buffer capacity");

  const buffer = new Uint8Array(memory.buffer, buffer_address() >>> 0, input.length);
  buffer.set(input);
  if (uppercase(input.length) !== 0) throw new Error("Uppercase conversion failed");
  return `${original}\n${new TextDecoder().decode(buffer)}`;
}
