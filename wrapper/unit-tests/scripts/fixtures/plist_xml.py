# XML property list cases written by hand.

from fixtures.plist_common import (ARR, BOOL, DATA, DATE, DICT, from_chain,
                                   INT, pcase, REAL, STR)


# ---- XML property lists written by hand ----------------------------------

HEAD = ('<?xml version="1.0" encoding="UTF-8"?>\n'
        '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" '
        '"http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n')


def plist(body, attributes=' version="1.0"'):
    return HEAD + '<plist' + attributes + '>' + body + '</plist>\n'


def xcase(name, body, expected, check=True):
    pcase('xml-' + name, plist(body), expected, check)


def xbad(name, text, check=True):
    pcase('invalid-xml-' + name, text, 'reject', check)


def xbad_body(name, body, check=True):
    xbad(name, plist(body), check)


def define_xml_cases():
    # Layout of the document
    pcase('xml-minimal', '<plist version="1.0"><string>a</string></plist>',
          STR('a'))
    pcase('xml-apple-layout',
          HEAD + '<plist version="1.0">\n<dict>\n\t<key>Version</key>\n'
          '\t<string>27.3</string>\n</dict>\n</plist>\n',
          DICT([('Version', STR('27.3'))]))
    pcase('xml-no-prolog-no-doctype',
          '<plist version="1.0"><true/></plist>', BOOL(True))
    pcase('xml-plist-without-attributes', '<plist><true/></plist>',
          BOOL(True))
    pcase('xml-plist-extra-attributes',
          '<plist version="1.0" foo=\'bar\' x="a>b"><true/></plist>',
          BOOL(True), check=False)
    pcase('xml-plist-whitespace-in-tag',
          '<plist  version = "1.0" ><true/></plist >', BOOL(True),
          check=False)
    pcase('xml-byte-order-mark',
          b'\xef\xbb\xbf' + plist('<string>bom</string>').encode('utf-8'),
          STR('bom'))
    pcase('xml-comments-around',
          '<?xml version="1.0"?><!-- b -->\n<!-- c -->'
          '<plist><!-- d --><array><!-- e --><true/><!-- f --></array>'
          '<!-- g --></plist><!-- h -->\n',
          ARR([BOOL(True)]))
    pcase('xml-processing-instruction-around',
          '<?a b?><plist><true/></plist><?c d?>', BOOL(True), check=False)
    pcase('xml-doctype-internal-subset',
          '<!DOCTYPE plist [ <!ELEMENT x ANY> <!-- > --> ]>'
          '<plist><string>s</string></plist>', STR('s'), check=False)
    pcase('xml-doctype-subset-with-gt',
          '<!DOCTYPE plist [ <!ENTITY e "a>b"> ]><plist><true/></plist>',
          BOOL(True), check=False)
    pcase('xml-crlf-line-ends',
          '<?xml version="1.0"?>\r\n<plist>\r\n<array>\r\n<true/>\r\n'
          '</array>\r\n</plist>\r\n', ARR([BOOL(True)]))
    pcase('xml-tabs-and-newlines-between-elements',
          '<plist>\n\t<dict>\n\t\t<key>a</key>\n\t\t<array>\n\t\t</array>'
          '\n\t</dict>\n</plist>', DICT([('a', ARR([]))]))
    pcase('xml-value-without-plist-element', '<string>bare</string>',
          STR('bare'), check=False)
    pcase('xml-value-without-plist-with-prolog',
          '<?xml version="1.0"?><dict><key>a</key><true/></dict>',
          DICT([('a', BOOL(True))]), check=False)

    # Empty element forms
    for name, tag, tree in [
            ('string', '<string/>', STR('')),
            ('string-space', '<string />', STR('')),
            ('string-open-close', '<string></string>', STR('')),
            ('array', '<array/>', ARR([])),
            ('array-open-close', '<array></array>', ARR([])),
            ('array-whitespace', '<array>\n \t</array>', ARR([])),
            ('dict', '<dict/>', DICT([])),
            ('dict-open-close', '<dict></dict>', DICT([])),
            ('dict-whitespace', '<dict> \n</dict>', DICT([])),
            ('true', '<true/>', BOOL(True)),
            ('true-space', '<true />', BOOL(True)),
            ('true-open-close', '<true></true>', BOOL(True)),
            ('true-whitespace', '<true> </true>', BOOL(True)),
            ('false', '<false/>', BOOL(False)),
            ('false-open-close', '<false></false>', BOOL(False)),
            ('data', '<data/>', DATA(b'')),
            ('data-open-close', '<data></data>', DATA(b'')),
            ('data-whitespace', '<data>  \n </data>', DATA(b''))]:
        xcase('empty-' + name, tag, tree, check=False)

    xcase('empty-key', '<dict><key/><string>v</string></dict>',
          DICT([('', STR('v'))]), check=False)
    xcase('empty-key-open-close',
          '<dict><key></key><string>v</string></dict>',
          DICT([('', STR('v'))]))
    xcase('whitespace-in-tags', '<array ><string >a</string ></array >',
          ARR([STR('a')]), check=False)

    # Strings and entities
    xcase('string-entities',
          '<string>&lt;&gt;&amp;&quot;&apos;</string>', STR('<>&"\''))
    xcase('string-numeric-decimal', '<string>&#65;&#233;&#8364;</string>',
          STR('Aé€'))
    xcase('string-numeric-hex', '<string>&#x41;&#xe9;&#x20AC;&#x20ac;</string>',
          STR('Aé€€'))
    xcase('string-numeric-astral', '<string>&#128512;&#x1F600;&#x10FFFF;'
          '&#x10000;</string>', STR('\U0001f600\U0001f600\U0010ffff'
                                    '\U00010000'))
    xcase('string-numeric-leading-zeros', '<string>&#0000065;&#x0041;</string>',
          STR('AA'))
    xcase('string-numeric-controls', '<string>&#9;&#10;&#13;&#x1F;</string>',
          STR('\t\n\r\x1f'), check=False)
    xcase('string-cdata', '<string><![CDATA[a<b>&c;]]></string>',
          STR('a<b>&c;'))
    xcase('string-cdata-empty', '<string><![CDATA[]]></string>', STR(''))
    xcase('string-cdata-mixed', '<string>x<![CDATA[<y>]]>z&amp;<![CDATA[]]]]>'
          '</string>', STR('x<y>z&]]'), check=False)
    xcase('string-cdata-brackets', '<string><![CDATA[a]b]]c]]></string>',
          STR('a]b]]c'))
    xcase('string-comment-inside', '<string>a<!-- c -->b</string>',
          STR('ab'))
    xcase('string-whitespace-kept', '<string>  a \n\t b  </string>',
          STR('  a \n\t b  '))
    xcase('string-unicode', '<string>é€中\U0001f600</string>',
          STR('é€中\U0001f600'))
    xcase('string-greater-than', '<string>a > b</string>', STR('a > b'))
    xcase('string-quotes', '<string>"it\'s"</string>', STR('"it\'s"'))
    xcase('string-entity-in-key', '<dict><key>a&amp;b&#x20;c</key>'
          '<true/></dict>', DICT([('a&b c', BOOL(True))]))
    xcase('string-cdata-in-key', '<dict><key><![CDATA[<k>]]></key><true/>'
          '</dict>', DICT([('<k>', BOOL(True))]))
    xcase('string-long', '<string>' + 'x' * 50000 + '</string>',
          STR('x' * 50000))

    # Entities and character references that are not accepted
    for name, text in [
            ('unknown', '&nbsp;'), ('unknown-name', '&foo;'),
            ('unterminated', '&amp'), ('bare-ampersand', 'a & b'),
            ('bare-ampersand-end', 'a &'), ('empty', '&;'),
            ('numeric-empty', '&#;'), ('numeric-hex-empty', '&#x;'),
            ('numeric-no-semicolon', '&#65'),
            ('numeric-sign-plus', '&#+65;'),
            ('numeric-sign-minus', '&#-65;'),
            ('numeric-upper-x', '&#X41;'),
            ('numeric-nul', '&#0;'), ('numeric-hex-nul', '&#x0;'),
            ('numeric-surrogate-low', '&#xD800;'),
            ('numeric-surrogate-high', '&#xDFFF;'),
            ('numeric-surrogate-decimal', '&#55296;'),
            ('numeric-above-unicode', '&#x110000;'),
            ('numeric-huge', '&#99999999999;'),
            ('numeric-not-a-digit', '&#12a;'),
            ('numeric-hex-not-a-digit', '&#x1g;'),
            ('numeric-space', '&# 65;'),
            ('upper-case-entity', '&LT;'), ('double-ampersand', '&&amp;')]:
        xbad_body('entity-' + name, '<string>' + text + '</string>')

    # Numbers and dates, kept as written
    for name, text, tree in [
            ('zero', '0', INT('0')), ('positive', '42', INT('42')),
            ('negative', '-42', INT('-42')), ('plus', '+7', INT('+7')),
            ('leading-zeros', '007', INT('007')),
            ('hex', '0x1F', INT('0x1F')), ('hex-upper-x', '0X1f', INT('0X1f')),
            ('trim', ' \n 5 \t ', INT('5')),
            ('int64-max', '9223372036854775807', INT('9223372036854775807')),
            ('int64-min', '-9223372036854775808',
             INT('-9223372036854775808')),
            ('uint64-max', '18446744073709551615',
             INT('18446744073709551615')),
            ('hex-uint64-max', '0xFFFFFFFFFFFFFFFF',
             INT('0xFFFFFFFFFFFFFFFF')),
            ('hex-int64-min-magnitude', '-0x8000000000000000',
             INT('-0x8000000000000000'))]:
        xcase('integer-' + name, '<integer>' + text + '</integer>', tree,
              check=False)

    for name, text in [
            ('empty', ''), ('space', '  '), ('letters', 'abc'),
            ('fraction', '1.5'), ('exponent', '1e3'), ('sign-only', '-'),
            ('plus-only', '+'), ('double-sign', '--1'), ('sign-plus-minus',
                                                           '+-1'),
            ('two-numbers', '1 2'), ('inner-space', '1 000'),
            ('underscore', '1_000'), ('comma', '1,000'),
            ('hex-empty', '0x'), ('hex-upper-empty', '0X'),
            ('hex-bad-digit', '0xG'), ('hex-with-decimal-point', '0x1.8'),
            ('octal-letter', '0o7'), ('binary-letter', '0b1'),
            ('above-uint64', '18446744073709551616'),
            ('below-int64', '-9223372036854775809'),
            ('hex-above-uint64', '0x10000000000000000'),
            ('hex-below-int64', '-0x8000000000000001'),
            ('huge', '9' * 100),
            ('arabic-digits', '١٢'),
            ('fullwidth-digits', '１２'),
            ('sign-after', '5-'), ('nul-text', '5&#0;')]:
        xbad_body('integer-' + name, '<integer>' + text + '</integer>',
                  check=False)

    xbad_body('integer-empty-element', '<integer/>')
    xbad_body('integer-nested-element', '<integer><b>5</b></integer>')

    for name, text, tree in [
            ('simple', '1.5', REAL('1.5')),
            ('negative', '-0.25', REAL('-0.25')),
            ('exponent', '1e100', REAL('1e100')),
            ('trim', ' \n 2.5 ', REAL('2.5')),
            ('kept-as-written', '1.50', REAL('1.50')),
            ('infinity', 'inf', REAL('inf')),
            ('nan', 'nan', REAL('nan')),
            ('plist-infinity', '+infinity', REAL('+infinity'))]:
        xcase('real-' + name, '<real>' + text + '</real>', tree, check=False)

    # Only non-empty text is required of a real and of a date; plistlib
    # checks the number and the date (documented in plist.h)
    xcase('real-not-a-number', '<real>abc</real>', REAL('abc'), check=False)
    xcase('date-not-a-date', '<date>yesterday</date>', DATE('yesterday'),
          check=False)
    xcase('date', '<date>2026-11-19T12:00:00Z</date>',
          DATE('2026-11-19T12:00:00Z'), check=False)
    xcase('date-trim', '<date>\n 2001-01-01T00:00:00Z \n</date>',
          DATE('2001-01-01T00:00:00Z'), check=False)
    xbad_body('real-empty', '<real></real>')
    xbad_body('real-whitespace', '<real> \n</real>')
    xbad_body('real-empty-element', '<real/>')
    xbad_body('date-empty', '<date></date>')
    xbad_body('date-whitespace', '<date>  </date>')
    xbad_body('date-empty-element', '<date/>')

    # Data
    def data_case(name, text, expected, check=False):
        pcase('xml-data-' + name, plist('<data>' + text + '</data>'),
              expected, check)

    data_case('padded-3', 'QUJD', DATA(b'ABC'))
    data_case('padded-2', 'QUI=', DATA(b'AB'))
    data_case('padded-1', 'QQ==', DATA(b'A'))
    data_case('empty', '', DATA(b''))
    data_case('whitespace', ' Q U\nJ\tD\r\n', DATA(b'ABC'))
    data_case('whitespace-in-padding', 'QQ = =\n', DATA(b'A'))
    data_case('unpadded-2', 'QUI', DATA(b'AB'))
    data_case('unpadded-1', 'QQ', DATA(b'A'))
    data_case('unpadded-after-full-group', 'QUJDRA', DATA(b'ABCD'))
    data_case('all-characters',
              'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789'
              '+/', DATA(base64_decode('ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijkl'
                                      'mnopqrstuvwxyz0123456789+/')))
    data_case('non-zero-trailing-bits', 'QR==', DATA(b'A'))
    data_case('all-bytes', base64_encode(bytes(range(256))),
              DATA(bytes(range(256))), check=True)
    data_case('cdata', '<![CDATA[QUJD]]>', DATA(b'ABC'))
    data_case('comment-inside', 'QU<!-- x -->JD', DATA(b'ABC'))

    for name, text in [
            ('one-character', 'Q'), ('five-characters', 'QUJDQ'),
            ('padding-too-short', 'QQ='), ('padding-too-long', 'QQ==='),
            ('padding-only', '===='), ('padding-first', '=QQ='),
            ('padding-after-full-group', 'QUJD='),
            ('padding-after-full-group-2', 'QUJD=='),
            ('data-after-padding', 'QQ==QQ=='),
            ('data-after-padding-char', 'QQ=A'),
            ('data-after-padding-char-2', 'QUI=A'),
            ('url-safe-alphabet', 'QQ-_'), ('invalid-character', 'QQ!!'),
            ('invalid-character-middle', 'QU!JD'),
            ('nul-character', 'QU&#0;JD'), ('non-ascii', 'QUéJD'),
            ('non-breaking-space', 'QU\u00a0JD'),
            ('percent', 'QU%4AD'), ('equals-in-middle', 'QU=JD')]:
        pcase('invalid-xml-data-' + name,
              plist('<data>' + text + '</data>'), 'reject', check=False)

    # Structure
    xcase('dict-and-array',
          '<dict><key>a</key><array><integer>1</integer><dict/></array>'
          '<key>b</key><dict><key>c</key><string>d</string></dict></dict>',
          DICT([('a', ARR([INT('1'), DICT([])])),
                ('b', DICT([('c', STR('d'))]))]))
    xcase('dict-repeated-key',
          '<dict><key>a</key><integer>1</integer><key>b</key><integer>2'
          '</integer><key>a</key><integer>3</integer></dict>',
          DICT([('a', INT('1')), ('b', INT('2')), ('a', INT('3'))]))
    xcase('dict-order-kept',
          '<dict><key>z</key><true/><key>a</key><true/><key>m</key><true/>'
          '</dict>', DICT([('z', BOOL(True)), ('a', BOOL(True)),
                           ('m', BOOL(True))]))
    xcase('dict-comments-between',
          '<dict><!-- 1 --><key>a</key><!-- 2 --><true/><!-- 3 --></dict>',
          DICT([('a', BOOL(True))]))
    xcase('array-of-everything',
          '<array><string>s</string><integer>1</integer><real>1.5</real>'
          '<true/><false/><date>2001-01-01T00:00:00Z</date>'
          '<data>QQ==</data><array/><dict/></array>',
          ARR([STR('s'), INT('1'), REAL('1.5'), BOOL(True), BOOL(False),
               DATE('2001-01-01T00:00:00Z'), DATA(b'A'), ARR([]), DICT([])]),
          check=False)
    xcase('array-large',
          '<array>' + '<integer>7</integer>' * 3000 + '</array>',
          ARR([INT('7')] * 3000))
    xcase('dict-large', '<dict>' + ''.join(
        '<key>k%d</key><integer>%d</integer>' % (i, i)
        for i in range(2000)) + '</dict>',
          DICT([('k%d' % i, INT(str(i))) for i in range(2000)]))

    for name, body in [
            ('unknown-element', '<foo/>'),
            ('unknown-element-with-text', '<foo>x</foo>'),
            ('upper-case-element', '<STRING>a</STRING>'),
            ('key-at-top', '<key>a</key>'),
            ('key-in-array', '<array><key>a</key></array>'),
            ('dict-without-key', '<dict><string>a</string></dict>'),
            ('dict-key-without-value', '<dict><key>a</key></dict>'),
            ('dict-two-keys', '<dict><key>a</key><key>b</key><true/></dict>'),
            ('dict-two-values', '<dict><key>a</key><true/><true/></dict>'),
            ('dict-text', '<dict>text</dict>'),
            ('dict-key-nested', '<dict><key><b/></key><true/></dict>'),
            ('dict-key-attribute', '<dict><key id="1">a</key><true/></dict>'),
            ('dict-unclosed', '<dict><key>a</key><true/>'),
            ('dict-mismatched-end', '<dict><key>a</key><true/></array>'),
            ('array-text', '<array>text</array>'),
            ('array-unclosed', '<array><true/>'),
            ('array-mismatched-end', '<array><true/></dict>'),
            ('string-unclosed', '<string>a'),
            ('string-mismatched-end', '<string>a</key>'),
            ('string-end-with-junk', '<string>a</string junk>'),
            ('string-end-with-attribute', '<string>a</string a="b">'),
            ('string-nested-element', '<string><b>x</b></string>'),
            ('string-attribute', '<string a="b">x</string>'),
            ('string-empty-attribute', '<string a="b"/>'),
            ('true-text', '<true>x</true>'),
            ('true-attribute', '<true a="b"/>'),
            ('integer-attribute', '<integer a="b">1</integer>'),
            ('array-attribute', '<array a="b"/>'),
            ('dict-attribute', '<dict a="b"/>'),
            ('end-tag-only', '</string>'),
            ('space-before-name', '< string>a</string>'),
            ('slash-in-open-tag', '<string/ >a</string>'),
            ('empty-name', '<>a</>'),
            ('unterminated-tag', '<string'),
            ('unterminated-tag-attribute', '<string a="b'),
            ('unterminated-end-tag', '<string>a</string'),
            ('two-roots', '<string>a</string><string>b</string>'),
            ('text-after-value', '<string>a</string>text'),
            ('text-before-value', 'text<string>a</string>'),
            ('empty-plist-body', ''),
            ('nested-plist', '<plist><true/></plist>')]:
        xbad_body(name, body, check=(name != 'string-empty-attribute'))

    # The document
    for name, text in [
            ('empty', ''), ('space-only', ' \n\t'),
            ('prolog-only', '<?xml version="1.0"?>'),
            ('doctype-only', HEAD), ('comment-only', '<!-- a -->'),
            ('plist-self-closing', '<plist version="1.0"/>'),
            ('plist-empty', '<plist></plist>'),
            ('plist-unclosed', '<plist><true/>'),
            ('plist-mismatched-end', '<plist><true/></dict>'),
            ('plist-with-text', '<plist>x<true/></plist>'),
            ('plist-two-values', '<plist><true/><true/></plist>'),
            ('plist-key', '<plist><key>a</key></plist>'),
            ('after-plist-element', '<plist><true/></plist><true/>'),
            ('after-plist-text', '<plist><true/></plist>x'),
            ('after-plist-end-tag', '<plist><true/></plist></plist>'),
            ('after-plist-unterminated-comment', '<plist><true/></plist>'
                                                  '<!-- x'),
            ('lowercase-doctype', '<!doctype plist><plist><true/></plist>'),
            ('doctype-unterminated', '<!DOCTYPE plist <plist><true/></plist>'),
            ('doctype-subset-unterminated',
             '<!DOCTYPE plist [ <plist><true/></plist>'),
            ('comment-unterminated', '<!-- x <plist><true/></plist>'),
            ('comment-unterminated-in-string',
             '<plist><string>a<!-- b</string></plist>'),
            ('pi-unterminated', '<?xml version="1.0" <plist><true/></plist>'),
            ('cdata-unterminated', '<plist><string><![CDATA[a</string>'
                                   '</plist>'),
            ('cdata-outside-string', '<plist><![CDATA[x]]><true/></plist>'),
            ('bom-in-the-middle', '<plist>\xef\xbb\xbf<true/></plist>'),
            ('double-bom', '\xef\xbb\xbf\xef\xbb\xbf<plist><true/></plist>'),
            ('text-before-plist', 'x<plist><true/></plist>'),
            ('open-bracket', '<'), ('open-bang', '<!'), ('plain-text', 'abc'),
            ('json', '{"a": 1}'), ('openstep', '{ a = 1; }'),
            ('binary-header-in-xml', 'bplist00')]:
        xbad(name, text, check=(name not in ('plain-text',)))

    # Encodings: UTF-8 only
    xbad('utf16-le', '\ufeff<plist><true/></plist>'.encode('utf-16-le'))
    xbad('utf16-be', '\ufeff<plist><true/></plist>'.encode('utf-16-be'))
    xbad('utf16-le-no-bom', '<plist><true/></plist>'.encode('utf-16-le'))
    xbad('utf32-le', '\ufeff<plist><true/></plist>'.encode('utf-32-le'))

    # Depth: 64 nested arrays or dictionaries and a value inside
    xcase('depth-array-64', '<array>' * 64 + '<true/>' + '</array>' * 64,
          from_chain(64, 'arr', BOOL(True)))
    xcase('depth-dict-64', '<dict><key>a</key>' * 64 + '<true/>'
          + '</dict>' * 64, from_dict_chain(64, BOOL(True)))
    xcase('depth-array-empty-64', '<array>' * 63 + '<array/>'
          + '</array>' * 63, from_chain(63, 'arr', ARR([])))
    xbad_body('depth-array-65', '<array>' * 65 + '<true/>' + '</array>' * 65)
    xbad_body('depth-dict-65', '<dict><key>a</key>' * 65 + '<true/>'
              + '</dict>' * 65)
    xbad_body('depth-array-empty-65', '<array>' * 64 + '<array/>'
              + '</array>' * 64)
    xbad_body('depth-array-1000', '<array>' * 1000 + '</array>' * 1000)
    xbad_body('depth-array-unclosed', '<array>' * 5000)

    # Characters that XML does not allow, and line ends that XML turns into
    # LF. plistlib (expat) rejects the characters and changes the line ends;
    # CoreFoundation (plutil -convert json of macOS 26) keeps both as they
    # are, and so does the reader. Property lists are Apple's format.
    pcase('xml-control-character', plist('<string>a\x01b</string>'),
          STR('a\x01b'), check=False)
    pcase('xml-control-character-vt', plist('<string>a\x0bb</string>'),
          STR('a\x0bb'), check=False)
    pcase('xml-non-character', plist('<string>a\ufffeb</string>'),
          STR('a\ufffeb'), check=False)
    pcase('xml-line-end-in-string', plist('<string>a\r\nb\rc</string>'),
          STR('a\r\nb\rc'), check=False)

    # Bytes that are not UTF-8: the reader copies them, plistlib and
    # CoreFoundation reject the document.
    pcase('invalid-xml-invalid-utf8', plist('<string>a</string>').replace(
        '<string>a', '<string>aé').encode('latin-1'), 'reject')
    pcase('invalid-xml-truncated-utf8',
          plist('<string>a</string>').replace('<string>a', '<string>aé'
                                              ).encode('utf-8').replace(
              b'\xc3\xa9', b'\xc3'), 'reject')


def from_dict_chain(levels, leaf):
    tree = leaf

    for i in range(levels):
        tree = DICT([('a', tree)])

    return tree


def base64_encode(data):
    import base64
    return base64.b64encode(data).decode('ascii')


def base64_decode(text):
    import base64
    return base64.b64decode(text)
