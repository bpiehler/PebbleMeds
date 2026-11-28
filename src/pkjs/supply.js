// Counts down a med's supply as its doses are taken.
'use strict';

function hasSupply(med) {
  return !!med && typeof med.supply === 'number' && med.supply >= 0;
}

function perDose(med) {
  return med.perDose > 0 ? med.perDose : 1;
}

/**
 * Takes one dose from med.supply, if the med counts its supply.
 * Returns a refill message when the supply falls to its refill level, or null.
 */
function takeDose(med) {
  if (!hasSupply(med)) return null;
  var before = med.supply;
  med.supply = Math.max(0, before - perDose(med));
  var level = med.refillAt > 0 ? med.refillAt : 0;
  if (before > level && med.supply <= level) {
    return med.supply === 0 ? med.name + ' has run out.' : med.name + ': ' + med.supply + ' left.';
  }
  return null;
}

// Puts an undone dose back.
function returnDose(med) {
  if (hasSupply(med)) med.supply += perDose(med);
}

// Leaves the supply fields out of the config sent to the watch, which does not read them.
function watchReplacer(key, value) {
  return key === 'supply' || key === 'perDose' || key === 'refillAt' ? undefined : value;
}

module.exports = { takeDose: takeDose, returnDose: returnDose, hasSupply: hasSupply, watchReplacer: watchReplacer };
