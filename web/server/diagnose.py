"""Read-only checklist: can the web adapter really control this robot?

Pure functions, no network. They apply the SAME conditions the adapter applies (link.validate and the heating guard in
app.py) to a robot /api/status document and say which one fails and why. Nothing is sent to any device."""
from . import link

def _num(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool)

def diagnose(status):
    """Return a list of (ok, area, message). ok is True / False / None (None = informational)."""
    rows = []
    def add(ok, area, msg): rows.append((ok, area, msg))
    try:
        link.validate(status)
        add(True, 'Robot', 'Status has environment, node and heating blocks: the adapter accepts this robot.')
    except ValueError as err:
        add(False, 'Robot', str(err) + ' (is this the V6 robot firmware?)')
        return rows
    add(None, 'Robot', 'firmware %s, state %s, face %s, up %s s' % (status.get('firmware', '?'), status.get('state', '?'), status.get('expression', '?'), status.get('uptime_s', '?')))
    env = status.get('environment') or {}
    if env.get('valid') and _num(env.get('age_s')) and 0 <= env['age_s'] <= 120:
        add(True, 'Room sensor', '%s C, %s %%RH, %s s old (robot SHT3X, reads 1-2 C high from self-heating)' % (env.get('temperature'), env.get('humidity'), env['age_s']))
    else:
        add(False, 'Room sensor', 'no fresh valid reading; the adapter will store nothing and show dashes')
    n = status.get('node') or {}
    h = status.get('heating') or {}
    if not n.get('configured'):
        add(False, 'Heater node', 'NODE_HOST/NODE_TOKEN are not set in the robot secrets.h (robot uses the old Bluetooth path); web heating stays blocked')
    elif n.get('reachable') is not True:
        add(False, 'Heater node', 'robot cannot reach the node (%s). Check both boards are on the same Wi-Fi/hotspot and NODE_HOST is the node IP' % (n.get('detail') or 'no detail'))
    else:
        add(True, 'Heater node', 'reachable, status %s s old, verdict %s' % (n.get('age_s'), n.get('verdict')))
    if n.get('radiator_valid') is True and _num(n.get('radiator_c')) and -40 <= n['radiator_c'] <= 80:
        add(True, 'Radiator sensor', '%s C (DHT22 at the node)' % n['radiator_c'])
    else:
        add(False, 'Radiator sensor', 'node has no valid DHT22 reading')
    # ---- the adapter's own conditions before it will forward ONE heater press (see app.py: heating())
    guard = [
        (n.get('configured') is True and n.get('reachable') is True, 'node configured and reachable'),
        (n.get('press_allowed') is True, 'node says a press is allowed (10 min lockout over)'),
        (n.get('radiator_valid') is True and _num(n.get('radiator_c')) and -40 <= n['radiator_c'] <= 80, 'valid radiator temperature'),
        (_num(n.get('age_s')) and 0 <= n['age_s'] <= 20, 'node data not older than 20 s'),
        (n.get('verdict') in ('none', 'confirmed', 'no_rise'), 'no observation still running (verdict is %s)' % n.get('verdict')),
        (n.get('last_press_http') in (0, 202), 'previous press not refused or failed (last_press_http=%s)' % n.get('last_press_http')),
        (h.get('auto_preheat') is False, 'automatic preheat is OFF on the robot'),
        (h.get('control_enabled') is True, 'robot heat control switch is ON (default is off)'),
        (h.get('cooldown_s') == 0, 'robot cooldown finished (%s s left)' % h.get('cooldown_s')),
        (h.get('presses_today', 3) in (0, 1, 2), 'fewer than 3 presses today (%s)' % h.get('presses_today')),
        (h.get('press_allowed_now') is True, 'robot policy allows a press now (%s)' % (h.get('press_blocked_reason') or 'ok')),
    ]
    failed = [m for ok, m in guard if not ok]
    if failed:
        add(None, 'Heating', 'would be BLOCKED now: ' + '; '.join(failed) + '. This is normal and safe; nothing is sent.')
    else:
        add(True, 'Heating', 'every condition is met: one supervised press could be forwarded (the adapter still needs "Allow supervised" at connect time and a confirmation click)')
    prox = status.get('proximity') or {}
    add(None, 'Obstacle sensor', 'VL53L0X %s' % ('available' if prox.get('available') else 'NOT available: the robot has no obstacle protection, keep movement to short supervised steps'))
    return rows
