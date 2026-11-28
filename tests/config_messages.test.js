const { configMessages, clipUtf8, MED_MAX, MED_MAX_APLITE } = require('../src/pkjs/config_messages');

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

  test('an empty list still sends the settings', () => {
    expect(configMessages({ meds: [] })).toEqual(['{}']);
  });

  test('sends no more meds than the watch holds', () => {
    const meds = [];
    for (let i = 0; i < MED_MAX + 3; i++) meds.push(med(i));
    expect(configMessages({ meds, settings: {} })).toHaveLength(MED_MAX + 1);
  });

  test('aplite gets no more meds than it holds', () => {
    const meds = [];
    for (let i = 0; i < MED_MAX; i++) meds.push(med(i));
    expect(configMessages({ meds, settings: {} }, 'aplite')).toHaveLength(MED_MAX_APLITE + 1);
    expect(configMessages({ meds, settings: {} }, 'basalt')).toHaveLength(MED_MAX + 1);
  });

  test('cuts text to what the watch keeps', () => {
    const long = med(1);
    long.taker = 'T'.repeat(60);
    long.name = 'N'.repeat(60);
    long.dose = 'D'.repeat(60);
    const [part] = configMessages({ meds: [long], settings: {} }).map((p) => JSON.parse(p));
    expect(part.taker).toHaveLength(23);
    expect(part.name).toHaveLength(31);
    expect(part.dose).toHaveLength(23);
  });

  test('each message fits the aplite inbox', () => {
    const big = med(1);
    big.taker = '"'.repeat(60);
    big.name = '\\'.repeat(60);
    big.dose = '\u00e9'.repeat(60);
    big.times = [{ h: 18, m: 30 }, { h: 12, m: 30 }, { h: 16, m: 45 }, { h: 22, m: 45 }];
    big.weekMask = 127;
    big.intervalHours = 168;
    big.startHour = 23;
    big.startMinute = 59;
    big.lastTakenTs = 1700000000;
    big.paused = true;
    const [part] = configMessages({ meds: [big], settings: {} });
    // 512 B inbox, less the dictionary header and the two index tuples.
    expect(Buffer.byteLength(part) + 1).toBeLessThan(480);
  });
});

describe('clipUtf8', () => {
  test('keeps short text', () => {
    expect(clipUtf8('Aspirin', 31)).toBe('Aspirin');
  });

  test('does not split a character', () => {
    expect(clipUtf8('\u00e9\u00e9', 3)).toBe('\u00e9');
    expect(clipUtf8('a\ud83d\udc8a', 4)).toBe('a');
    expect(clipUtf8('a\ud83d\udc8a', 5)).toBe('a\ud83d\udc8a');
  });
});
