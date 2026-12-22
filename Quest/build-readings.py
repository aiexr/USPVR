"""Regenerate readings.tsv.gz from NINJAL's unidic-mecab-2.1.2_src.zip.

https://clrd.ninjal.ac.jp/unidic_archive/cwj/2.1.2/unidic-mecab-2.1.2_src.zip
The checked-in word list keeps the normal Quest build offline.
"""
import csv
import gzip
import hashlib
import io
from pathlib import Path
import re
import sys
from zipfile import ZipFile

root = Path(__file__).resolve().parent
source = Path(sys.argv[1])
with source.open('rb') as stream:
    digest = hashlib.sha256()
    for chunk in iter(lambda: stream.read(1 << 20), b''):
        digest.update(chunk)
if digest.hexdigest() != '6cce98269214ce7de6159f61a25ffc5b436375c098cc86d6aa98c0605cbf90d4':
    sys.exit('Expected the original UniDic 2.1.2 source archive')

words = {}
with ZipFile(source) as archive:
    prefix = 'unidic-mecab-2.1.2_src/'
    (root / 'licenses/UniDic.txt').write_bytes(archive.read(prefix + 'BSD'))
    with archive.open(prefix + 'lex.csv') as lexicon:
        for row in csv.reader(io.TextIOWrapper(lexicon, encoding='utf-8')):
            word = row[0]
            if not re.fullmatch('[一-鿿][一-鿿々ぁ-ゖァ-ヺー]*', word):
                continue
            # Lemmata preserve spellings like トウキョウ rather than トーキョー.
            # Inflections need the surface pronunciation instead.
            kana = row[13]
            if word == row[14] and kana == row[15] and 'ー' in kana:
                kana = row[10]
            if not re.fullmatch('[ァ-ヺー]+', kana):
                continue
            cost = int(row[3])
            if row[4] in ('接尾辞', '接頭辞', '記号') or row[5] == '固有名詞':
                cost += 1500
            options = words.setdefault(word, {})
            options[kana] = min(cost, options.get(kana, cost))

# Group by first character, longest first, for prefix lookup during a scan.
with gzip.GzipFile(root / 'readings.tsv.gz', 'wb', mtime=0) as out:
    for word in sorted(words, key=lambda w: (w[0], -len(w), w)):
        ranked = sorted(words[word], key=words[word].get)
        readings = [k for k in ranked[:2] if words[word][k] <= words[word][ranked[0]] + 3700]
        out.write(('\t'.join([word, *readings]) + '\n').encode())
print(len(words), 'Japanese headwords')
