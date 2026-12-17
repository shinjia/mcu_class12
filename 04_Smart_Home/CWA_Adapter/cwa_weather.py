"""Fetch official CWA forecast, normalize one city, and atomically write bridge JSON."""
import argparse, json, os, sys, time, tempfile
from datetime import datetime, timedelta, timezone
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import urlopen

TW = timezone(timedelta(hours=8))
API = 'https://opendata.cwa.gov.tw/api/v1/rest/datastore/F-C0032-001'
LABELS = {'臺北市': 'Taipei', '新北市': 'New Taipei', '桃園市': 'Taoyuan',
          '基隆市': 'Keelung', '臺中市': 'Taichung', '臺南市': 'Tainan', '高雄市': 'Kaohsiung'}

def clock(text):
    dt = datetime.fromisoformat(text.replace('Z', '+00:00'))
    return dt.replace(tzinfo=TW) if dt.tzinfo is None else dt.astimezone(TW)

def make_card(payload, city, now):
    if str(payload.get('success')).lower() not in ('true', '1'):
        raise ValueError('unsuccessful response')
    matches = [x for x in payload['records']['location'] if x['locationName'] == city]
    if len(matches) != 1:
        raise ValueError('city missing or ambiguous')
    period = {}
    for elem in matches[0]['weatherElement']:
        name = elem.get('elementName')
        if name not in ('PoP', 'MinT', 'MaxT'):
            continue
        for row in elem['time']:
            a, b = clock(row['startTime']), clock(row['endTime'])
            if a <= now < b:
                period.setdefault((a, b), {})[name] = int(row['parameter']['parameterName'])
    viable = [(a,b,vals) for (a,b),vals in period.items() if len(vals) == 3]
    if len(viable) != 1:
        raise ValueError('no complete active forecast period')
    a,b,v = viable[0]
    if not (-60 <= v['MinT'] <= v['MaxT'] <= 65 and 0 <= v['PoP'] <= 100):
        raise ValueError('forecast out of range')
    end_or_six_hours = max(1, min(21600, int((b-now).total_seconds())))
    return {'label': LABELS.get(city,'CWA Forecast'),
            'value': f"{v['MinT']}-{v['MaxT']}C / Rain {v['PoP']}%",
            'time': f'{a:%m/%d %H:%M}-{b:%m/%d %H:%M}', 'source':'CWA forecast',
            'kind':'live','stale':False,'observed_at':now.isoformat(timespec='seconds'),
            'max_age_s':end_or_six_hours}

def write_atomic(dest, card):
    dest = Path(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    fd, path = tempfile.mkstemp(dir=dest.parent, prefix='.cwa-', suffix='.tmp')
    try:
        with os.fdopen(fd, 'w', encoding='utf-8') as f:
            json.dump({'weather': card}, f, ensure_ascii=True, indent=2)
        os.replace(path, dest)
    finally:
        if os.path.exists(path):
            os.unlink(path)

def main():
    p = argparse.ArgumentParser()
    p.add_argument('--city', default='臺北市')
    p.add_argument('--out', default='cwa-live.json', type=Path)
    p.add_argument('--interval', default=900, type=int)
    p.add_argument('--once', action='store_true')
    p.add_argument('--fixture', type=Path, help='local schema test only; never marked live')
    p.add_argument('--at', help='explicit ISO time for fixture')
    args = p.parse_args()
    if args.at and not args.fixture:
        p.error('--at only with --fixture')
    if args.interval < 300:
        p.error('--interval must be at least 300 seconds')
    secret = os.getenv('CWA_API_KEY', '').strip()
    if not args.fixture and not secret:
        p.error('set CWA_API_KEY on your computer; do not share the key')
    while True:
        try:
            now = clock(args.at) if args.at else datetime.now(TW)
            if args.fixture:
                data = json.loads(args.fixture.read_text(encoding='utf-8'))
            else:
                params = {'Authorization':secret,'locationName':args.city,'format':'JSON'}
                with urlopen(API+'?'+urlencode(params),timeout=12) as response:
                    data = json.loads(response.read(2_000_000))
            card = make_card(data, args.city, now)
            if args.fixture:
                card.update(kind='sample',source='CWA demo schema')
            write_atomic(args.out, card)
            print('weather published to local file:', card['kind'], card['time'], flush=True)
        except (ValueError, KeyError, TypeError, OSError) as e:
            # Never print the request URL or exception message containing a key.
            print(f'CWA update unavailable ({type(e).__name__}); latest valid file unchanged.', file=sys.stderr, flush=True)
            if args.once or args.fixture:
                return 1
        if args.once or args.fixture:
            return 0
        time.sleep(args.interval)

if __name__ == '__main__':
    raise SystemExit(main())
