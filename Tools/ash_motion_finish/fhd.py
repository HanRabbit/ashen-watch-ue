"""Compare every archived 1080p on-route repeat in the delivery review."""
import json
import sys
from pathlib import Path
from performance import read_run, summarize

if __name__ == '__main__':
    base, final = map(Path, sys.argv[1:])
    groups = {'previous': [base / n for n in ('old-1080', 'fhd-old-a', 'fhd-old-b')],
              'final': [final / n for n in ('new-1080', 'new-1080-b', 'new-1080-c')]}
    result = {}
    for name, directories in groups.items():
        rows, runs = [], {}
        for directory in directories:
            info, samples = read_run(directory, '1080')
            if not info['ok']:
                raise ValueError((directory, info['errors']))
            rows.extend(samples)
            runs[directory.name] = summarize(samples)
        result[name] = {'combined': summarize(rows), 'individual': runs}
    print(json.dumps(result, indent=2))
