'use strict';

const { takeDose, returnDose, watchReplacer } = require('../src/pkjs/supply');

describe('takeDose', () => {
  test('counts down by the dose and warns once at the refill level', () => {
    const med = { name: 'Aspirin', supply: 7, perDose: 2, refillAt: 4 };
    expect(takeDose(med)).toBeNull();
    expect(med.supply).toBe(5);
    expect(takeDose(med)).toBe('Aspirin: 3 left.');
    expect(takeDose(med)).toBeNull();
    expect(med.supply).toBe(1);
  });

  test('warns when it runs out and stops at zero', () => {
    const med = { name: 'Vit D', supply: 1 };
    expect(takeDose(med)).toBe('Vit D has run out.');
    expect(med.supply).toBe(0);
    expect(takeDose(med)).toBeNull();
    expect(med.supply).toBe(0);
  });

  test('leaves a med that does not count its supply alone', () => {
    const med = { name: 'A' };
    expect(takeDose(med)).toBeNull();
    expect(med).toEqual({ name: 'A' });
  });
});

describe('returnDose', () => {
  test('puts an undone dose back', () => {
    const med = { name: 'A', supply: 3, perDose: 2 };
    returnDose(med);
    expect(med.supply).toBe(5);
  });
});

describe('watchReplacer', () => {
  test('the config for the watch leaves out the supply fields', () => {
    const cfg = { meds: [{ name: 'Aspirin', supply: 30, perDose: 2, refillAt: 7 }], settings: { snoozeMins: 10 } };
    expect(JSON.parse(JSON.stringify(cfg, watchReplacer))).toEqual({ meds: [{ name: 'Aspirin' }], settings: { snoozeMins: 10 } });
  });
});
