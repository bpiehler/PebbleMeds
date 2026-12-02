const { keepWatchChanges } = require('../src/pkjs/watch_fields');

const med = (extra) => Object.assign({ medId: 'm1', name: 'Aspirin', taker: 'Self' }, extra);
const cfg = (...meds) => ({ meds, settings: {} });

describe('keepWatchChanges', () => {
  test('keeps a Taken that came while the page was open', () => {
    const page = keepWatchChanges(cfg(med({ lastTakenTs: 100 })), cfg(med({ lastTakenTs: 200 })),
                                  cfg(med({ lastTakenTs: 100, name: 'Aspirin 81' })));
    expect(page.meds[0]).toEqual(med({ lastTakenTs: 200, name: 'Aspirin 81' }));
  });

  test('keeps a pause and a resume from the watch', () => {
    expect(keepWatchChanges(cfg(med()), cfg(med({ paused: true })), cfg(med())).meds[0].paused).toBe(true);
    const resumed = keepWatchChanges(cfg(med({ paused: true })), cfg(med()), cfg(med({ paused: true })));
    expect(resumed.meds[0]).not.toHaveProperty('paused');
  });

  test('the page wins for a field it changed', () => {
    const page = keepWatchChanges(cfg(med()), cfg(med({ paused: true })), cfg(med({ paused: false })));
    expect(page.meds[0].paused).toBe(false);
  });

  test('keeps an undone Taken', () => {
    const page = keepWatchChanges(cfg(med({ lastTakenTs: 200 })), cfg(med({ lastTakenTs: 100 })),
                                  cfg(med({ lastTakenTs: 200 })));
    expect(page.meds[0].lastTakenTs).toBe(100);
  });

  test('leaves new meds and meds without an id alone', () => {
    const fresh = { medId: 'm2', name: 'New', taker: 'Self' };
    const noId = { name: 'Old', taker: 'Self', lastTakenTs: 5 };
    const page = keepWatchChanges(cfg(med(), noId), cfg(med({ lastTakenTs: 9 }), noId),
                                  cfg(fresh, Object.assign({}, noId)));
    expect(page.meds).toEqual([fresh, noId]);
  });

  test('returns the page when nothing was saved', () => {
    const page = cfg(med());
    expect(keepWatchChanges(null, null, page)).toBe(page);
  });
});
