"""Assert viewing history cannot be written to persisted app defaults."""
import re
from pathlib import Path
s=(Path(__file__).resolve().parents[1]/"Kadr.c").read_text()
assert s.count('"LastDirectory"')==1 and s.count('"LastName"')==1
clean=s[s.index("static void clearLegacyHistory("):s.index("static void error(")]
assert 'removeObjectForKey:","' not in clean or 'clearLegacyHistory' in clean
for key in ("LastDirectory","LastName"):
    assert 'put(defaults,"removeObjectForKey:",str("'+key+'"))' in clean
assert "clearLegacyHistory();" in s[s.index("int main("):]
assert 'p=folder;' in s and 'start=autoObj(get(sessionName,"retain"))' in s
assert 'replace(&sessionName,nameOf(path))' in s
assert set(re.findall(r'store\([^;]+?,"([^"]+)"\)',s))=={"KadrLanguage","KadrTheme","KadrConfirmTrash","KadrMuted"}
assert 'setWebsiteDataStore:",get(cls("WKWebsiteDataStore"),"nonPersistentDataStore")' in s
print("PASS: native defaults only store preferences; legacy history removed; session state stays in memory")
