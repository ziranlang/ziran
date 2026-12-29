"""Observe every public Rfc822Token and Rfc822Tokenizer member against Android sources."""
import json
from pathlib import Path
import sys

import value_classes as values

TOKEN = 'android/text/util/Rfc822Token'
TOKENIZER = TOKEN + 'izer'


def sources(archive):
    # Keep every method body. Omit framework annotations and the enclosing
    # widget dependency, which has no role in standalone tokenization.
    files = {}
    for owner in (TOKEN, TOKENIZER):
        source = archive.read('src/' + owner + '.java').decode()
        for fragment in ('@android.ravenwood.annotation.RavenwoodKeepWholeClass',
                         'import android.annotation.Nullable;', '@Nullable',
                         'import android.widget.MultiAutoCompleteTextView;',
                         ' implements MultiAutoCompleteTextView.Tokenizer'):
            source = source.replace(fragment, '')
        files[owner] = source
    return files


TOKEN_CASES = [
    ('<init>(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V',
     'Rfc822Token t = new Rfc822Token(null, "first@example.org", null);', 't.toString()'),
    ('getName()Ljava/lang/String;', '', 't.getName()'),
    ('getAddress()Ljava/lang/String;', '', 't.getAddress()'),
    ('getComment()Ljava/lang/String;', '', 't.getComment()'),
    ('setName(Ljava/lang/String;)V', 'Rfc822Token alias = t; alias.setName("Doe, Jane");', 't.getName()'),
    ('setAddress(Ljava/lang/String;)V', 't.setAddress("j@example.org");', 'alias.getAddress()'),
    ('setComment(Ljava/lang/String;)V', 't.setComment("team (HQ)");', 'alias.getComment()'),
    ('toString()Ljava/lang/String;', '', 't.toString()'),
    ('equals(Ljava/lang/Object;)Z', 'Rfc822Token u = new Rfc822Token(t.getName(), t.getAddress(), t.getComment());',
     't.equals(u) + "/" + t.equals(null) + "/" + t.equals("Jane")'),
    ('hashCode()I', 'u.setAddress(null);', 't.hashCode() + "/" + u.hashCode() + "/" + t.equals(u)'),
    ('quoteName(Ljava/lang/String;)Ljava/lang/String;', '', r'Rfc822Token.quoteName("A\\B\"C")'),
    ('quoteComment(Ljava/lang/String;)Ljava/lang/String;', '', r'Rfc822Token.quoteComment("(x)\\y\"")'),
    ('quoteNameIfNecessary(Ljava/lang/String;)Ljava/lang/String;', '',
     'Rfc822Token.quoteNameIfNecessary("Team 4") + "/" + Rfc822Token.quoteNameIfNecessary("Éva")'),
]
TOKENIZER_CASES = [
    ('<init>()V', 'Rfc822Tokenizer tokenizer = new Rfc822Tokenizer();', 'tokenizer.terminateToken("ready")'),
    ('findTokenEnd(Ljava/lang/CharSequence;I)I',
     r'String s = "\"Doe, Jane\" (a(b;c)d) <x;y>,   joe@example.org; , <z>";',
     'tokenizer.findTokenEnd(s, 0) + "/" + tokenizer.findTokenEnd(s, 32)'),
    ('findTokenStart(Ljava/lang/CharSequence;I)I', '',
     'tokenizer.findTokenStart(s, 30) + "/" + tokenizer.findTokenStart(s, 33) + "/" + tokenizer.findTokenStart(s, s.length())'),
    ('terminateToken(Ljava/lang/CharSequence;)Ljava/lang/CharSequence;', '', '"[" + tokenizer.terminateToken("a, ") + "]"'),
    ('tokenize(Ljava/lang/CharSequence;)[Landroid/text/util/Rfc822Token;',
     'Rfc822Token[] a = Rfc822Tokenizer.tokenize(s);',
     'a.length + "/" + a[0].toString() + "/" + a[1].getName() + "/" + a[1].getAddress() + "/" + a[2].getName()'),
    ('tokenize(Ljava/lang/CharSequence;Ljava/util/Collection;)V',
     'ArrayList<Rfc822Token> list = new ArrayList<Rfc822Token>(); list.add(t); '
     r'Rfc822Tokenizer.tokenize("  A   B (x\\)y)<a>; \"foo\\\"bar\" <b>", list);',
     'list.size() + "/" + list.get(0).getName() + "/" + list.get(1).toString() + "/" + list.get(2).toString()'),
]


def generate(archive, platform):
    lines = ['import android.text.util.*;', 'import java.util.ArrayList;',
             'public class MailTokens { public static void main(String[] args) {']
    ids = []
    for owner, cases in ((TOKEN, TOKEN_CASES), (TOKENIZER, TOKENIZER_CASES)):
        members = [owner + '#' + desc for desc, _, _ in cases]
        if set(members) != values.members(platform.read(owner + '.class'), owner):
            raise ValueError('Unexpected SDK surface for ' + owner)
        ids.extend(members)
        for _, setup, observation in cases:
            if setup:
                lines.append(setup)
            lines.append('System.out.println(' + observation + ');')
    return sources(archive), {'MailTokens': dict(ids=ids, source='\n'.join([*lines, '}}', '']))}


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
