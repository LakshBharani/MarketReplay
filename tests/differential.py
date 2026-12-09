#!/usr/bin/env python3
"""Independent list-based matching oracle. No C++ algorithm/indexing is reused."""
import json
import random
import re
import subprocess
import sys
from pathlib import Path

class Reference:
    def __init__(self):
        self.orders = []

    def apply(self, line):
        words = line.split()
        accepted = False
        trades = []
        try:
            if any(not re.fullmatch(r"[+-]?[0-9]+", w) for w in words[1:] if w not in ("B", "S")):
                raise ValueError()
            kind, ident = words[0], int(words[1])
            if not 0 < ident <= 2**63-1:
                raise ValueError()
            active = next((o for o in self.orders if o[0] == ident), None)
            incoming = None
            if kind == 'C' and len(words) == 2 and active:
                self.orders.remove(active)
                accepted = True
            elif kind in ('A', 'R'):
                if kind == 'A':
                    if len(words) != 5 or active or words[2] not in ('B', 'S'):
                        raise ValueError()
                    side, price, qty = words[2], int(words[3]), int(words[4])
                else:
                    if len(words) != 4 or not active:
                        raise ValueError()
                    side, price, qty = active[1], int(words[2]), int(words[3])
                if not 0 < price <= 10**9 or not 0 < qty <= 10**9:
                    raise ValueError()
                if kind == 'R':
                    self.orders.remove(active)
                incoming = [ident, side, price, qty]
                accepted = True
            else:
                if not accepted:
                    raise ValueError()
            if incoming:
                start_qty = incoming[3]
                filled = 0
                while incoming[3]:
                    eligible = [o for o in self.orders if o[1] != incoming[1] and
                                (o[2] <= incoming[2] if incoming[1] == 'B' else o[2] >= incoming[2])]
                    if not eligible:
                        break
                    best_price = (min if incoming[1] == 'B' else max)(o[2] for o in eligible)
                    # The first surviving list entry at best price has time priority.
                    resting = next(o for o in eligible if o[2] == best_price)
                    quantity = min(incoming[3], resting[3])
                    trades.append([ident if side == 'B' else resting[0],
                                   resting[0] if side == 'B' else ident, best_price, quantity])
                    incoming[3] -= quantity
                    resting[3] -= quantity
                    filled += quantity
                    if not resting[3]:
                        self.orders.remove(resting)
                assert start_qty == filled + incoming[3]
                if incoming[3]:
                    self.orders.append(incoming)
        except (ValueError, IndexError, OverflowError):
            accepted = False
        # Stable sort preserves the independent insertion-list time ordering.
        state = sorted(self.orders, key=lambda o: (0, -o[2]) if o[1] == 'B' else (1, o[2]))
        assert all(o[3] > 0 for o in state)
        bids = [o[2] for o in state if o[1] == 'B']
        asks = [o[2] for o in state if o[1] == 'S']
        assert not bids or not asks or max(bids) < min(asks)
        return {'accepted': accepted, 'trades': trades, 'book': [list(o) for o in state]}

def run(binary, events):
    result = subprocess.run([str(binary)], input='\n'.join(events)+'\n', text=True,
                            capture_output=True, check=True)
    actual = [json.loads(line) for line in result.stdout.splitlines()]
    oracle = Reference()
    assert len(actual) == len(events)
    for i, (event, observed) in enumerate(zip(events, actual)):
        expected = oracle.apply(event)
        assert expected == observed, {'index': i, 'event': event, 'expected': expected, 'actual': observed}
    return actual

def main():
    binary = Path(sys.argv[1]).resolve()
    # Partial fills, resting-price execution, best price then FIFO, replace loses priority.
    targeted = [
        'A 1 S 101 10', 'A 2 S 100 7', 'A 3 S 100 8', 'A 4 B 102 10',
        'R 3 100 5', 'A 5 S 100 6', 'R 3 100 5', 'A 6 B 100 7',
        'C 3', 'C 999', 'A 5 B 99 1', 'R 5 -1 10', 'A 7 B 98 4', 'R 7 102 20',
        'A 8 B 100 0', 'A -1 B 100 1', 'A 9 X 100 1', 'A 9 B 100 1 extra',
        'R 9 100 5', '', 'A 9223372036854775808 B 1 1', 'A 10 B 1000000001 1',
        'A 10 B 1 1000000001', 'A 10 B 1 1.5', 'C 1 extra', 'Q 1',
        'A 1B 100 1', 'A 2 B100 1', 'C 1x', 'A +12 B +99 +2', 'C +12',
        'A 90 S 500 1000000000', 'A 91 B 500 1000000000',
    ]
    rows = run(binary, targeted)
    assert rows[3]['trades'] == [[4,2,100,7],[4,3,100,3]]
    assert rows[7]['trades'] == [[6,5,100,6],[6,3,100,1]]
    count = len(targeted)
    for seed in range(50):
        rng = random.Random(seed)
        events = []
        for _ in range(1000):
            choice = rng.randrange(10)
            ident = rng.randrange(1,151)
            if choice < 6:
                events.append(f'A {ident} {rng.choice(["B","S"])} {rng.randrange(95,106)} {rng.randrange(1,51)}')
            elif choice < 8:
                events.append(f'C {ident}')
            else:
                events.append(f'R {ident} {rng.randrange(95,106)} {rng.randrange(0,51)}')
        run(binary, events)
        count += len(events)
    # Deterministic replay must preserve exact output, independently of a prior process.
    first = run(binary, targeted)
    assert first == run(binary, targeted)
    print(json.dumps({'passed': True, 'random_streams': 50, 'random_events': 50000,
                      'targeted_events': len(targeted), 'compared_event_states': count,
                      'deterministic_replays': 2}))

if __name__ == '__main__':
    main()
