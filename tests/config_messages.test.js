const { configMessages, medUid, MED_MAX } = require('../src/pkjs/config_messages');

function med(n) {
  return {
    medId: 'id-' + n, taker: 'Self', name: 'Med ' + n, dose: '10 mg',
    scheduleType: 'fixed', times: [{ h: 8, m: 0 }, { h: 20, m: 0 }],
    shape: 'round', color: 'GColorRichBrilliantLavender', vibePattern: 'double',
  };
}

describe('configMessages', () => {
  test('sends each med, then the settings', () => {
    const cfg = { meds: [med(1), med(2)], settings: { snoozeMins: 10, privacyMode: true } };
    const parts = configMessages(cfg).map((p) => JSON.parse(p));
    expect(parts).toHaveLength(3);
    expect(parts[0].name).toBe('Med 1');
    expect(parts[1].name).toBe('Med 2');
    expect(parts[2]).toEqual({ snoozeMins: 10, privacyMode: true });
  });

  test('leaves out the fields the watch does not read', () => {
    const cfg = { meds: [med(1)], settings: { snoozeMins: 10, knownTakers: ['Self', 'Rex'] } };
    const parts = configMessages(cfg).map((p) => JSON.parse(p));
    expect(parts[0].medId).toBeUndefined();
    expect(parts[0].times).toEqual([{ h: 8, m: 0 }, { h: 20, m: 0 }]);
    expect(parts[1].knownTakers).toBeUndefined();
  });

  test('sends a uid in place of the medId', () => {
    const parts = configMessages({ meds: [med(1), { name: 'No id' }] }).map((p) => JSON.parse(p));
    expect(parts[0].uid).toBe(medUid('id-1'));
    expect(parts[1].uid).toBeUndefined();
  });

  test('sends no uid for meds whose uids clash', () => {
    // These two medIds hash to the same uid.
    expect(medUid('id-149599')).toBe(medUid('id-312382'));
    const meds = [{ medId: 'id-149599' }, { medId: 'id-1' }, { medId: 'id-312382' }];
    const parts = configMessages({ meds: meds }).map((p) => JSON.parse(p));
    expect(parts[0].uid).toBeUndefined();
    expect(parts[1].uid).toBe(medUid('id-1'));
    expect(parts[2].uid).toBeUndefined();
  });

  test('a uid fits in 31 bits and is never 0', () => {
    ['id-1', 'id-2', 'a', ''.padEnd(36, 'f')].forEach((id) => {
      const uid = medUid(id);
      expect(uid).toBeGreaterThan(0);
      expect(uid).toBeLessThan(2 ** 31);
    });
    expect(medUid('id-1')).not.toBe(medUid('id-2'));
    expect(medUid('')).toBe(0);
  });

  test('an empty list still sends the settings', () => {
    expect(configMessages({ meds: [] })).toEqual(['{}']);
  });

  test('sends no more meds than the watch holds', () => {
    const meds = [];
    for (let i = 0; i < MED_MAX + 3; i++) meds.push(med(i));
    expect(configMessages({ meds, settings: {} })).toHaveLength(MED_MAX + 1);
  });

  test('each message fits the watch inbox with long names', () => {
    const big = med(1);
    big.taker = 'T'.repeat(60);
    big.name = 'N'.repeat(60);
    big.dose = 'D'.repeat(60);
    big.times = [{ h: 8, m: 0 }, { h: 12, m: 30 }, { h: 16, m: 0 }, { h: 22, m: 45 }];
    big.lastTakenTs = 1700000000;
    big.paused = true;
    const [part] = configMessages({ meds: [big], settings: {} });
    // 768 B inbox, less the dictionary header and the two index tuples.
    expect(Buffer.byteLength(part) + 1).toBeLessThan(700);
  });
});
