// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The browser's count of reliable messages (#325) - the same cases
// tst_resume.cpp checks for the native one.
//
//     node plugins/clay_network/tests/delivery.test.js
const assert = require('assert')
const path = require('path')
const D = require(path.join(__dirname, '..', 'delivery.js'))

const cases = []
function test(name, fn) { cases.push({ name, fn }) }

test('what counts', () => {
    for (const msg of [{ t: 'm' }, { t: 'o' }, { t: 'y', sys: 'roster' }, { t: 'x' }])
        assert.strictEqual(D.counts(msg), true, JSON.stringify(msg))
    for (const msg of [{ t: 'y', sys: 'bye' }, { t: 'y', sys: 'out' },
                       ...['p', 'P', 'h', 'H', 'R', 's', 'b'].map(t => ({ t }))])
        assert.strictEqual(D.counts(msg), false, JSON.stringify(msg))
})

test('only what is not confirmed is kept', () => {
    const d = D.create()
    assert.ok(d.reaches(0))
    for (const m of ['a', 'b', 'c']) d.sent(m, 1)
    assert.deepStrictEqual(d.kept(), ['a', 'b', 'c'])
    assert.ok(d.confirm(2))
    assert.deepStrictEqual(d.kept(), ['c'])
    assert.ok(d.confirm(2))
    d.sent('d', 1)
    assert.deepStrictEqual(d.kept(), ['c', 'd'])
    for (const never of [1, 0, -1, 5, undefined, '3', NaN]) {
        assert.ok(!d.confirm(never))
        assert.strictEqual(d.kept().length, 2)
    }
    assert.ok(d.confirm(4))
    assert.deepStrictEqual(d.kept(), [])
})

test('what does not fit cannot be made up for', () => {
    const d = D.create(10)
    d.sent('1', 4)
    d.sent('2', 4)
    assert.ok(d.reaches(0))
    d.sent('3', 4)
    assert.deepStrictEqual(d.kept(), ['2', '3'])
    assert.ok(!d.reaches(0))
    assert.ok(d.reaches(1))
    assert.ok(d.confirm(3))
    d.sent('4', 4)
    assert.ok(d.reaches(3))
    d.sent('5', 11)
    assert.deepStrictEqual(d.kept(), [])
    assert.ok(!d.reaches(4))
    assert.ok(d.reaches(5))
})

test('the other one is told in time', () => {
    const d = D.create()
    assert.strictEqual(d.tell(), 0)
    assert.ok(!d.took(1024 * 1024 - 1))
    assert.ok(d.took(1))
    assert.strictEqual(d.tell(), 2)
    assert.ok(!d.took(1))
    assert.strictEqual(d.tell(), 3)
})

let failed = 0
for (const c of cases) {
    try { c.fn(); console.log('ok   ' + c.name) }
    catch (e) { failed++; console.log('FAIL ' + c.name + '\n' + e.stack) }
}
console.log((cases.length - failed) + '/' + cases.length + ' passed')
process.exit(failed ? 1 : 0)
