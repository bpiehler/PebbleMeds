const { wouldWipeWatch } = require('../src/pkjs/config_guard');

const med = { name: 'Aspirin', taker: 'Self' };

describe('wouldWipeWatch', () => {
  test('blocks an empty list when the phone has no config', () => {
    expect(wouldWipeWatch(null, { meds: [], settings: {} })).toBe(true);
  });

  test('blocks an empty list when the phone has no meds', () => {
    expect(wouldWipeWatch({ meds: [] }, { meds: [], settings: {} })).toBe(true);
  });

  test('allows removing the last med', () => {
    expect(wouldWipeWatch({ meds: [med] }, { meds: [], settings: {} })).toBe(false);
  });

  test('allows a list with meds', () => {
    expect(wouldWipeWatch(null, { meds: [med], settings: {} })).toBe(false);
  });
});
