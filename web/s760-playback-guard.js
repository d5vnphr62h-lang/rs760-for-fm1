/**
 * Invalidates asynchronous key-start work when its pointer is released or
 * playback sources are replaced. A voice is owned by the pointer request that
 * created it; stale completions cannot publish a voice into a later epoch.
 */
export class S760PlaybackGuard {
  constructor() {
    this.epoch = 0;
    this.requests = new Map();
  }

  begin(pointerId) {
    const request = { pointerId, epoch: this.epoch, voice: null };
    this.requests.set(pointerId, request);
    return request;
  }

  isCurrent(request) {
    return Boolean(request &&
      request.epoch === this.epoch &&
      this.requests.get(request.pointerId) === request);
  }

  attachVoice(request, voice) {
    if (!voice || !this.isCurrent(request)) return false;
    request.voice = voice;
    return true;
  }

  release(pointerId) {
    const request = this.requests.get(pointerId);
    if (!request) return null;
    this.requests.delete(pointerId);
    return request.voice;
  }

  invalidate() {
    this.epoch += 1;
    this.requests.clear();
    return this.epoch;
  }
}
