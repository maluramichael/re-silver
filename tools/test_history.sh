#!/bin/sh
# Prüft .githooks/re-history mit den Hooks dieses Projekts in einem Wegwerf-Repo:  sh tools/test_history.sh
here=$(cd "$(dirname "$0")/.." && pwd)
t=$(mktemp -d) || exit 1
trap 'rm -rf "$t"' EXIT
fail=0
export GRAPHIFY_SKIP_HOOK=1 RE_CHECK_SKIP=1
export RE_PRIVATE_WORDS="$t/words.txt"
printf '(^|[^[:alnum:]_])geheimrechner([^[:alnum:]_]|$)\r\n' > "$t/words.txt"

git init -q --bare "$t/remote.git"
git init -q -b master "$t/repo" && cd "$t/repo" || exit 1
mkdir -p .githooks
cp "$here/.githooks/commit-msg" "$here/.githooks/pre-commit" "$here/.githooks/pre-push" "$here/.githooks/re-history" .githooks/
git config core.hooksPath "$t/repo/.githooks"
git config user.name t && git config user.email t@example.invalid
git remote add origin "$t/remote.git"

expect() {  # expect ok|nein "Name" befehl...
  want=$1 name=$2
  shift 2
  if "$@" > "$t/out" 2>&1; then got=ok; else got=nein; fi
  if [ $got = $want ]; then echo "  gut    $name"; else echo "  FALSCH $name"; cat "$t/out"; fail=1; fi
}
commit() { git commit -q --allow-empty -m "$1"; }

expect ok   "normaler Text mit Karte, Version und .local" commit "#3598: SDK 10.0.22621.0, Bilder in .local/bin, users/ bleibt"
expect nein "Wort aus der Liste" commit "Lauf auf Geheimrechner"
expect nein "Windows-Benutzerpfad" commit 'Pfad C:\Users\x\spiel'
expect nein "Unix-Benutzerpfad" commit "Pfad /Users/x/spiel"
expect nein "private IP" commit "Server 192.168.1.20"
expect nein "Tailnet-Name" commit "siehe nas.beispiel.ts.net"
expect nein "Link auf eine Sitzung" commit "siehe https://claude.ai/code/abc"
expect ok   "Fehlalarm mit RE_MSG_OK" env RE_MSG_OK=1 git commit -q --allow-empty -m "geheimrechner"
git reset -q --hard HEAD~1

expect ok   "Push gerader History" git push -q origin master
git commit -q --allow-empty --no-verify -m "Lauf auf geheimrechner"
expect nein "Push eines am Hook vorbei erzeugten Textes" git push -q origin master
git reset -q --hard HEAD~1
git checkout -q -b seite && commit "Zweig" && git checkout -q master && commit "master" && git merge -q --no-ff --no-verify -m "Merge seite" seite
expect nein "Push mit Merge-Commit" git push -q origin master
expect nein "Push mit Merge-Commit trotz RE_MSG_OK" env RE_MSG_OK=1 git push -q origin master
expect ok   "Löschen eines Zweigs" sh -c 'git push -q origin seite && git push -q origin :seite'
git reset -q --hard HEAD~2
# Dateiinhalte
datei() { printf '%s\n' "$2" > "$1" && git add "$1" && git commit -q -m "Datei"; }
weg() { git rm -qf --cached "$1" && rm -f "$1"; }
expect ok   "die Prüfung selbst ist sauber" sh -c 'git add .githooks && git commit -q -m Hooks'
expect ok   "Platzhalter-Pfad und Autor in README" datei README.md 'C:/Users/<name>/x von Michael Malura'
for fall in 'Lauf auf geheimrechner' 'C:\Users\x\spiel' '"C:\Users\x"' 'host=192.168.1.20'; do
  expect nein "Datei mit $fall" datei a.txt "$fall"
  weg a.txt
done
printf 'a\.txt:.*geheimrechner\n' > .re-allow
expect ok   "Ausnahme aus .re-allow" datei a.txt 'Gegner geheimrechner'
printf 'host=10.1.2.3\n' > b.txt && git add b.txt && git commit -q --no-verify -m "vorbei"
expect nein "Push einer am Hook vorbei eingecheckten Datei" git push -q origin master
[ $fail = 0 ] && echo "alles gut"
exit $fail
