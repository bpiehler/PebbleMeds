const { matchMeds, remapLog } = require('../src/pkjs/log_remap');

const a = { medId: 'a', name: 'Aspirin', taker: 'Self' };
const b = { medId: 'b', name: 'Biotin', taker: 'Self' };
const c = { medId: 'c', name: 'Calcium', taker: 'Rex' };

describe('matchMeds', () => {
  test('follows a deleted med', () => {
    expect(matchMeds([a, b, c], [b, c])).toEqual([-1, 0, 1]);
  });

  test('follows a move', () => {
    expect(matchMeds([a, b, c], [c, a, b])).toEqual([1, 2, 0]);
  });

  test('matches by name and taker without medId', () => {
    const old = [{ name: 'Aspirin', taker: 'Self' }, { name: 'Aspirin', taker: 'Rex' }];
    expect(matchMeds(old, [old[1], old[0]])).toEqual([1, 0]);
  });

  test('keeps the order of meds that look the same', () => {
    const x = { name: 'Aspirin', taker: 'Self' };
    expect(matchMeds([x, x], [x, x])).toEqual([0, 1]);
  });

  test('a renamed med with the same medId still matches', () => {
    expect(matchMeds([a], [Object.assign({}, a, { name: 'Aspirin 81' })])).toEqual([0]);
  });
});

describe('remapLog', () => {
  test('moves entries and drops those of removed meds', () => {
    const log = [
      { medIndex: 0, ts: 100, status: 'taken' },
      { medIndex: 1, ts: 200, status: 'skipped' },
      { medIndex: 2, ts: 300, status: 'taken' },
    ];
    expect(remapLog(log, { meds: [a, b, c] }, { meds: [c, b] })).toEqual([
      { medIndex: 1, ts: 200, status: 'skipped' },
      { medIndex: 0, ts: 300, status: 'taken' },
    ]);
  });
});
