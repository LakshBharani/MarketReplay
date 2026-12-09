#!/usr/bin/env python3
"""Freeze the first benchmark report; no model, market data or network is involved."""
import hashlib
import json
import platform
import subprocess
from datetime import datetime, timezone
from pathlib import Path

root = Path(__file__).resolve().parents[1]
binary = root / 'build/marketreplay'
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
result = json.loads(subprocess.check_output([str(binary), '--benchmark'], text=True))
assert result['timed_batches'] == 2000 and result['measured_replays'] == 20
assert len(result['batch_nanoseconds_sorted']) == 2000
assert len(result['replay_rates_sorted']) == 20
report = {
    'recorded_utc': datetime.now(timezone.utc).isoformat(),
    'command': './build/marketreplay --benchmark',
    'build_command': 'make CXX=c++ CXXFLAGS="-std=c++20 -O3 -DNDEBUG -Wall -Wextra -Wpedantic"',
    'compiler': subprocess.check_output(['c++', '--version'], text=True).strip(),
    'platform': platform.platform(), 'architecture': platform.machine(),
    'cpu': subprocess.check_output(['sysctl', '-n', 'machdep.cpu.brand_string'], text=True).strip() if platform.system() == 'Darwin' else platform.processor(),
    'source_sha256': {str(p.relative_to(root)): digest(p) for p in sorted((root/'src').glob('*'))},
    'binary_sha256': digest(binary),
    'scope': 'Single-thread in-memory C++ core; synthetic foreground flow over 1024 passive orders; excludes stdin parsing, JSON snapshots, setup, IPC, networking, exchange data and real trading.',
    'timing': 'steady_clock around each batch of 1000 apply calls; nearest-rank p50/p99 of 2000 measured batches; replay throughput uses sum of timed batches, median of20 replays. Warmup3 replays excluded. Trade checksum consumed to prevent dead-code elimination.',
    'result': result,
}
out = root / 'bench/sample-report.json'
if out.exists():
    raise SystemExit('Refusing to overwrite frozen sample-report.json; rename it explicitly for another run.')
out.write_text(json.dumps(report, indent=2)+'\n')
print(json.dumps({k:v for k,v in result.items() if not isinstance(v,list)},indent=2))
