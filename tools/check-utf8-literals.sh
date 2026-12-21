#!/usr/bin/env bash
# Fails when a string literal under app-v3/src holds a raw non-ASCII byte (#159).
#
# juce::String(const char*) reads its argument as ASCII: a literal "—" asserts
# in a Debug build (juce_String.cpp:314) and comes out as mojibake in a Release
# one. Write the bytes escaped and say they are UTF-8, as the rest of the code
# does:
#
#     juce::String(juce::CharPointer_UTF8("\xe2\x80\x94"))    // —
#
# u8"..." literals are left alone. Comments are skipped: a non-ASCII character
# in prose is fine.
#
# Usage: tools/check-utf8-literals.sh [<dir>]    (default app-v3/src; run by ctest)
set -euo pipefail
cd "$(dirname "$0")/.."
dir="${1:-app-v3/src}"
[ -d "$dir" ] || { echo "check-utf8-literals: no directory $dir" >&2; exit 2; }

files=()
while IFS= read -r -d '' f; do files+=("$f"); done \
    < <(find "$dir" -type f \( -name '*.cpp' -o -name '*.h' -o -name '*.mm' \) -print0 | sort -z)
[ "${#files[@]}" -gt 0 ] || { echo "check-utf8-literals: no sources under $dir" >&2; exit 2; }

status=0
perl - "${files[@]}" <<'PERL' || status=$?
use strict;
use warnings;

my $found = 0;
for my $file (@ARGV) {
    open(my $fh, '<:raw', $file) or die "cannot read $file: $!\n";
    my $in_block = 0;
    while (my $line = <$fh>) {
        # One left-to-right pass: comments, character literals and string
        # literals are recognised in the order they start, so a quote inside
        # a comment is no string and "//" inside a string is no comment.
        pos($line) = 0;
        while (pos($line) < length($line)) {
            if ($in_block) {
                if ($line =~ m{\G.*?\*/}gc) { $in_block = 0 } else { last }
            }
            elsif ($line =~ m{\G//}gc)  { last }
            elsif ($line =~ m{\G/\*}gc) { $in_block = 1 }
            elsif ($line =~ m{\G'(?:[^'\\\n]|\\.)*'}gc) { }
            elsif ($line =~ m{\G(u8)?"((?:[^"\\\n]|\\.)*)"}gc) {
                my ($u8, $body) = ($1, $2);
                if (!defined $u8 && $body =~ /[^\x00-\x7F]/) {
                    print "$file:$.: raw non-ASCII in a string literal: \"$body\"\n";
                    $found = 1;
                }
            }
            else { $line =~ m{\G.}gcs }
        }
    }
    close($fh);
}
exit($found ? 1 : 0);
PERL

if [ "$status" -eq 1 ]; then
    echo "Escape the bytes and wrap them, e.g. juce::CharPointer_UTF8(\"\\xe2\\x80\\x94\") for an em dash." >&2
fi
exit "$status"
