import json, re, sys, collections, math
import numpy as np

hertz = [31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000]
at = np.log2(hertz)

# Published curves

popular = [-18.9, -14, -9.2, -5.2, -1.8, 0.6, 0.8, 1.6, 2.3, 1.7, 1.2, 1, 1.1, 1, 0, -1.1, -1.7, -2.1, -3.3, -4.2, -5.9, -7.7, -9.8, -11.1, -12.6, -14.7, -18.4, -22.3]
popular_spread = [9.3, 9.9, 10.1, 9.7, 7.8, 5.8, 4.7, 3.8, 3.3, 2.9, 2.8, 2.8, 2.8, 2.8, 2.9, 3.1, 3.2, 3.6, 4.2, 4.6, 5, 5.1, 5.5, 5.8, 6.2, 6.6, 7.4, 8.1]
speech = {
    'Speech, lower voice': [-52.6, -36.5, -23.6, -13.6, -6.5, -2.6, 0.7, -0.2, 1.2, 2.7, 3, 5.4, 5.6, 3.6, -1.3, -3.9, -3.3, -4.7, -8.3, -8.1, -10.1, -11, -12.6, -13.7, -14.6, -15.1, -17.3, -16.6],
    'Speech, higher voice': [-39.8, -33.7, -28.7, -24.7, -21.7, -19.7, -17.2, -3.9, 4.9, 3.6, 0.8, 4.4, 4.5, 3.2, 0.7, -2.9, -5, -5.6, -8.5, -10, -10.6, -12, -12.6, -12, -12.4, -12.2, -14.5, -16.2],
}
speech_spread = [8, 8, 8, 8, 8, 8, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5]

# Open data: Bark band powers of AcousticBrainz, one JSON line for each recording

edges = np.array([0, 50, 100, 150, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500, 20500.])
low, high = np.maximum(edges[:-1], 25), edges[1:]
middle = np.sqrt(low * high)
kinds = [
    ('Metal', r'.*metal|metalcore|deathcore|grindcore'), ('Hip-hop', r'(.* )?(hip.?hop|rap)'), ('R&B', r'(contemporary |alternative )?(r&b|rnb|r & b)|(neo |southern )?soul|funk'),
    ('Reggae', r'(roots )?reggae|dub|dancehall|ska'), ('Country', r'(alternative |alt.?)?country( rock)?|bluegrass|americana'), ('Blues', r'(electric |delta |chicago )?blues'),
    ('Jazz', r'(vocal |acid |free |cool |latin |contemporary |smooth )?jazz|bebop|hard bop|swing|big band|fusion'), ('Ambient', r'(dark )?ambient|new age|drone'),
    ('Electronic', r'electronica?|techno|(deep |tech |progressive )?house|trance|idm|drum (&|and|n) bass|dubstep|dance|edm|electro|downtempo|breakbeat'),
    ('Folk', r'(indie |contemporary )?folk|singer.?songwriter|acoustic|celtic'), ('Classical', r'classical|baroque|opera|romantic|renaissance|chamber music|symphony|early music'),
    ('Rock', r'(alternative|indie|hard|classic|progressive|psychedelic|punk|soft|garage|blues|post.?punk)? ?rock|punk|alternative|indie|grunge|rock (&|and) roll|new wave|post-rock'),
    ('Pop', r'(synth|electro|indie|dance|power|teen|k-?|j-?)?[ -]?pop')]

works = [
    ('Organ', r'\borgan\b|orgel|bux ?wv|chorale prelude|orgue'), ('Harpsichord', r'harpsichord|clavecin|cembalo'),
    ('Solo strings', r'(violin|cello|viola)\b.*\bsolo|solo (violin|cello|viola)|cello suite|unaccompanied'), ('Lute and guitar', r'\blute|guitar|theorbo|laute'),
    ('Chamber music', r'quartet|quintet|\btrio\b|sextet|octet|(violin|cello|viola|flute|clarinet) sonata|sonata (for|in .* for) (violin|cello|viola|flute|clarinet)|quartett'),
    ('Choir and orchestra', r'requiem|\bmass\b|missa|oratori|cantata|kantate|gloria|credo|kyrie|sanctus|agnus dei|magnificat|passion|te deum|stabat mater|messiah'),
    ('Vocal ensemble', r'motet|madrigal|a cappella|chant'),
    ('Orchestra', r'symphon|sinfonie|overture|ouvert|tone poem|ballet|orchestral|concerto|konzert'),
    ('Piano', r'piano|nocturne|[eé]tude|mazurka|polonaise|ballade|scherzo|gymnop|gnossienne|bagatelle|intermezzo|klavier')]
early = r'bach|vivaldi|h[aä]ndel|telemann|corelli|purcell|rameau|lully|albinoni|torelli|geminiani|locatelli|biber|zelenka|monteverdi|couperin|scarlatti|heinichen|muffat|marcello|fasch'

def work(r):
    text = r['ti'] + ' ' + r['al']
    for source in (r['ti'], r['al']):
        for name, rule in works:
            if re.search(rule, source):
                if name in ('Orchestra', 'Piano') and re.search(early, r['c']) and not re.search(r'c\.? ?p\.? ?e\.?|carl philipp|johann christian', r['c']): return 'Baroque orchestra' if name == 'Orchestra' else None
                if name == 'Piano' and re.search(r'concerto|orchestra', text): return 'Orchestra'
                return name

def person(name):
    words = re.sub(r'[^\w ]', ' ', name.split(';')[0].split('(')[0]).split()
    if ',' in name and words: return words[0]
    return words[-1] if words else ''

def kind(tags):
    for tag in tags:
        for part in re.split(r'[;,/|]', tag):
            for name, rule in kinds:
                if re.fullmatch(rule, part.strip()): return name

def flat(level, hz):
    use = (np.array(hz) >= 200) & (np.array(hz) <= 2000)
    return level - level[..., use].mean(-1, keepdims=True)

def balanced(groups):
    means = np.array([np.mean(g, 0) for g in groups.values()])
    middle = means.mean(0)
    apart = np.array([np.mean((np.array(g) - middle) ** 2, 0) for g in groups.values()])
    return middle, np.sqrt(apart.mean(0)), len(groups), sum(map(len, groups.values()))

def open_data(path):
    groups, seen = collections.defaultdict(lambda: collections.defaultdict(list)), set()
    pieces = collections.defaultdict(lambda: collections.defaultdict(list))
    for line in open(path):
        r = json.loads(line)
        name = kind(r['g'])
        who = r['c'] if name == 'Classical' else r['a']
        if name is None or not who or not r['loss'] or r['rate'] is None or r['sec'] is None or r['sec'] < 60 or r['id'] in seen: continue
        power = np.array(r['m'])
        if power.shape != (27,) or not np.all(np.isfinite(power)) or power[2:24].min() <= 0: continue
        seen.add(r['id'])
        level = flat(10 * np.log10(np.maximum(power, 1e-20) / (edges[1:] - edges[:-1]) * middle), middle)
        groups[name][person(who) if name == 'Classical' else re.sub(r'\W+', ' ', who).strip()].append(level)
        if name == 'Classical' and work(r): pieces[work(r)][person(who)].append(level)
    return {k: balanced(v) for k, v in groups.items()}, pieces

def smooth(v):
    p = np.pad(v, 1, 'edge')
    return p[:-2] / 4 + p[1:-1] / 2 + p[2:] / 4

def onto(level, hz): return np.interp(at, np.log2(hz), level)

if __name__ == '__main__':
    data, survey, out = sys.argv[1:4]
    found, pieces = open_data(data)
    base = np.mean([found[k][0] for k in ('Pop', 'Rock', 'Electronic', 'Hip-hop', 'R&B', 'Metal', 'Country') if k in found and found[k][2] >= 30], 0)
    rows = [('Any music', 'Music', np.array(popular), np.array(popular_spread), 'The average of 12,345 popular recordings, and how much they differ')]
    use = middle >= 60
    report = {}
    for name in ['Pop', 'Rock', 'Metal', 'Electronic', 'Hip-hop', 'R&B', 'Country', 'Folk', 'Blues', 'Jazz', 'Reggae', 'Ambient', 'Classical']:
        if name not in found or found[name][2] < 30: print(name, 'left out', found.get(name, (0, 0, 0, 0))[2:]); continue
        level, spread, people, count = found[name]
        shape = np.array(popular) + smooth(onto((level - base)[use], middle[use]))
        rows.append((name, 'Music', flat(shape, hertz), smooth(onto(spread[use], middle[use])), f'{count:,} recordings by {people:,} ' + ('composers' if name == 'Classical' else 'artists') + ', each counted equally'))
        report[name] = dict(level=(level + 0).tolist(), people=people, count=count)
    s = json.load(open(survey))
    for name in s['order']:
        both, apart = collections.defaultdict(list), []
        for who, all in s['groups'][name].items(): both[person(who)] += [flat(onto(np.array(x), s['hz']), hertz) for x in all]
        for who, all in pieces[name].items():
            more = [flat(np.array(popular) + onto((x - base)[use], middle[use]), hertz) for x in all]
            if who in both: apart.append((who, np.mean(more, 0) - np.mean(both[who], 0)))
            both[who] += more
        level, spread, people, count = balanced(both)
        print(f'{name:22s} {people:4d} composers {count:5d} recordings', 'open data minus collection, 100 Hz to 10 kHz:', *(f'{who} {np.sqrt(np.mean(d[5:26] ** 2)):.1f} dB' for who, d in apart))
        if people < 8: continue
        rows.append((name, 'Classical music', flat(smooth(level), hertz), smooth(spread), f'{count:,} recordings of {people:,} composers, each composer counted equally'))
    for name, level in speech.items(): rows.append((name, 'Speech', np.array(level), np.array(speech_spread), 'Natural speech in several languages, not a produced voice'))
    number = lambda x: (lambda t: t + 'f' if '.' in t else t)(f'{round(float(x), 1) + 0:g}')
    line = lambda v: ', '.join(number(x) for x in v)
    with open(out, 'w') as f:
        f.write('#pragma once\n#include <array>\n\nnamespace openwork::eq\n{\nstruct Style\n{\n    const char *name, *group, *source;\n    std::array<float, 28> level, spread;\n};\n\n')
        f.write('inline constexpr std::array<float, 28> styleHertz { ' + line(hertz) + ' };\n\ninline constexpr std::array<Style, %d> styles\n{{\n' % len(rows))
        for name, group, level, spread, source in rows: f.write('    { "%s", "%s", "%s",\n      { %s },\n      { %s } },\n' % (name, group, source, line(level), line(np.maximum(spread, 1.5))))
        f.write('}};\n}\n')
    json.dump(dict(middle=middle.tolist(), base=base.tolist(), styles=report), open(out + '.json', 'w'))
