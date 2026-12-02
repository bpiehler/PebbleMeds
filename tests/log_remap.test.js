const { matchMeds, remapLog, actionMedIndex } = require('../src/pkjs/log_remap');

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

describe('actionMedIndex', () => {
  const { medUid } = require('../src/pkjs/config_messages');

  test('keeps the index when the med there has the uid', () => {
    expect(actionMedIndex([a, b, c], 1, medUid('b'))).toBe(1);
  });

  test('finds a med that moved', () => {
    expect(actionMedIndex([b, c], 1, medUid('b'))).toBe(0);
  });

  test('finds a renamed med', () => {
    expect(actionMedIndex([c, Object.assign({}, b, { name: 'Biotin 5mg' })], 0, medUid('b'))).toBe(1);
  });

  test('gives -1 for a med that was deleted', () => {
    expect(actionMedIndex([a, c], 1, medUid('b'))).toBe(-1);
  });

  test('keeps the index when meds share the uid', () => {
    const x = { medId: 'id-149599' }, y = { medId: 'id-312382' };
    expect(actionMedIndex([x, a, y], 2, medUid('id-149599'))).toBe(2);
  });

  test('keeps the index from a watch that sends no uid', () => {
    expect(actionMedIndex([b, c], 1, undefined)).toBe(1);
  });
});
