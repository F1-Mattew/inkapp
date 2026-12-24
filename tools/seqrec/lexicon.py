"""Fit the word lists to a maths notebook.

usage: python3 lexicon.py COURSES_DIR MODELS_DIR
The lists (lexicon-fr.txt, lexicon-en.txt: "word count", most frequent first)
come from film subtitles, where "pente" is rarer than many insults. Here:
- a word of the courses counts at least as much as a common word, the more so
  if the courses use it often; missing ones are added;
- vulgar words are left out: they can still be written, but a badly written
  word never turns into one.
Running it twice gives the same lists; run it again when the courses change."""
import collections, glob, os, re, sys

WORD = re.compile(r"[a-zàâäçèéêëîïôöùûüÿ]+")
VULGAR = {
    'fr': r'put(e|es|ain|ains)|salop\w*|salaud\w*|conn(ard|arde|asse|ards|asses)|encul\w*|nique\w*|niqu(er|é|ée)|'
          r'merd\w*|emmerd\w*|bite\w?|couill\w*|chatte\w?|chier|chiant\w*|bord\w?el|pédé\w?|tapett\w*|bais(er|é|ée|es|ait)|'
          r'baise|branl\w*|foutre|suc(e|er|es)|nichons?|fuck\w*|bitch\w*|shit\w*',
    'en': r'\w*fuck\w*|(bull|horse|chicken|dip)?shit(s|e|ty|ting|ter|less|load|head|heads|hole|holes)?|bitch\w*|cunts?|cocks?|cocksucker\w*|dick(s|head)?|pussy|pussies|ass|asses|asshole\w*|'
          r'whores?|sluts?|bastards?|nigg\w*|fag\w*|tits?|dildo\w*|blowjob\w*|motherf\w*|prick\w?|wank\w*|twat\w?',
}
# lines of a lesson that are not prose: comments, card heads, keys without text, the insides of figures
SKIP = re.compile(r'^(#.*|==.*|(id|see|lab|level|minutes|answer|tolerance|figure)\b:.*|  +\w.*)$', re.M)


def course_words(root, lang):
    c = collections.Counter()
    for p in glob.glob(os.path.join(root, '**', '*.lesson'), recursive=True):
        if p.endswith('.fr.lesson') != (lang == 'fr'):
            continue
        t = SKIP.sub(' ', open(p, encoding='utf-8').read())
        t = re.sub(r'^[a-z]+:', ' ', t, flags=re.M)
        t = re.sub(r'\$\$.*?\$\$|\$[^$]*\$|\\\w+|\*\*?[^*\n]*\*\*?|https?:\S+', ' ', t, flags=re.S)
        c.update(w for w in WORD.findall(t.lower()) if len(w) > 2)
    return c


def main():
    courses, models = sys.argv[1:3]
    for lang in ('fr', 'en'):
        path = os.path.join(models, f'lexicon-{lang}.txt')
        count = {}
        for l in open(path, encoding='utf-8'):
            w, n = l.split()
            count[w] = int(n)
        bad = re.compile(VULGAR[lang])
        gone = [w for w in count if bad.fullmatch(w)]
        for w in gone:
            del count[w]
        used = {w: n for w, n in course_words(courses, lang).items() if n >= 4}
        common = max(count.values()) // 500  # about the 1000th word
        new = [w for w in used if w not in count]
        up = [w for w, n in used.items() if w in count and count[w] < common * min(n, 100) // 10]
        for w, n in used.items():
            count[w] = max(count.get(w, 0), common * min(n, 100) // 10)
        with open(path, 'w', encoding='utf-8') as f:
            for w, n in sorted(count.items(), key=lambda x: (-x[1], x[0])):
                f.write(f'{w} {n}\n')
        print(f'{lang}: {len(count)} words, {len(new)} added, {len(up)} raised, {len(gone)} left out')
        if os.environ.get('SHOW'):
            print(' '.join(sorted(new))); print(' '.join(sorted(gone)))


if __name__ == '__main__':
    main()
