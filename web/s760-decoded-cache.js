export class S760DecodedSampleCache {
  constructor(limit = 8) {
    if (!Number.isInteger(limit) || limit < 1) {
      throw new RangeError('Decoded sample cache limit must be a positive integer');
    }
    this.limit = limit;
    this.entries = new Map();
  }

  get(key) {
    if (!this.entries.has(key)) return undefined;
    const value = this.entries.get(key);
    this.entries.delete(key);
    this.entries.set(key, value);
    return value;
  }

  set(key, value) {
    if (value === undefined || value === null) {
      throw new TypeError('Decoded sample cache cannot store an empty value');
    }
    this.entries.delete(key);
    this.entries.set(key, value);
    while (this.entries.size > this.limit) {
      this.entries.delete(this.entries.keys().next().value);
    }
    return this;
  }

  delete(key) {
    return this.entries.delete(key);
  }

  clear() {
    this.entries.clear();
  }

  get size() {
    return this.entries.size;
  }
}
