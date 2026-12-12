"""Formatage des limites du compte Codex; aucune inference locale du quota."""
from datetime import datetime
import math


def select_limits(result):
    buckets = result.get('rateLimitsByLimitId') or {}
    if isinstance(buckets, dict) and isinstance(buckets.get('codex'), dict):
        return buckets['codex']
    limits = result.get('rateLimits')
    if isinstance(limits, dict) and limits.get('limitId') in (None, 'codex'):
        return limits
    return None


def number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def quota_text(limits, measured=None):
    stamp = (measured or datetime.now()).strftime('%d/%m/%Y %H:%M:%S')
    lines = ['Quota du compte Codex (partage) - releve ' + stamp + ' (heure Windows 11)']
    for key, fallback in [('primary', 'Fenetre courte'), ('secondary', 'Fenetre longue')]:
        window = (limits or {}).get(key) or {}
        duration = window.get('windowDurationMins')
        label = {300: '5 h', 10080: 'Hebdomadaire'}.get(duration, fallback)
        if number(duration) and duration > 0 and duration not in (300, 10080):
            if duration % 1440 == 0:
                label = '%g jours' % (duration / 1440)
            elif duration % 60 == 0:
                label = '%g h' % (duration / 60)
            else:
                label = '%g min' % duration
        used = window.get('usedPercent')
        remaining = ('%g %% restants' % max(0, 100 - used)
                     if number(used) and used >= 0 else 'indisponible')
        reset = window.get('resetsAt')
        reset_text = 'inconnu'
        if number(reset) and reset > 0:
            try:
                reset_text = datetime.fromtimestamp(reset).strftime('%d/%m/%Y %H:%M')
            except (ValueError, OverflowError, OSError):
                pass
        lines.append('%s : %s | renouvellement : %s' % (label, remaining, reset_text))
    return '\r\n'.join(lines)


def exhausted(limits):
    if not isinstance(limits, dict):
        return False
    if limits.get('rateLimitReachedType'):
        return True
    return any(number((limits.get(key) or {}).get('usedPercent')) and
               limits[key]['usedPercent'] >= 100 for key in ('primary', 'secondary'))
