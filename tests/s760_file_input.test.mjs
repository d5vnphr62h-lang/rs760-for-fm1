import test from 'node:test';
import assert from 'node:assert/strict';
import { takeSelectedFiles } from '../web/s760-file-input.js';
import { loadS760ObjectGraph } from '../web/s760-object-graph.js';

test('captures selected files before clearing the input for same-file reselection', () => {
  const file = { name: 'voice.wav' };
  const input = {
    files: [file],
    _value: 'C:\\fakepath\\voice.wav',
    get value() { return this._value; },
    set value(next) { this._value = next; if (next === '') this.files = []; },
  };
  assert.deepEqual(takeSelectedFiles(input), [file]);
  assert.equal(input.value, '');
  assert.deepEqual(takeSelectedFiles(input), []);
});

test('CD-ROM graph loader aborts a stalled request after the configured timeout', async () => {
  const previous = globalThis.fetch;
  globalThis.fetch = (_url, { signal }) => new Promise((_resolve, reject) => {
    signal.addEventListener('abort', () => {
      const error = new Error('aborted');
      error.name = 'AbortError';
      reject(error);
    }, { once: true });
  });
  try {
    await assert.rejects(
      loadS760ObjectGraph('https://example.test/hang', { timeoutMs: 10 }),
      /timed out after 10 ms/,
    );
  } finally {
    globalThis.fetch = previous;
  }
});
