#!/bin/sh
# Exercise real Git and SVN updates without a network connection.
set -eu

cd "$(dirname "$0")"
tool="$PWD/../../build/dq-pkg"
work=$(mktemp -d)
trap 'rm -r "$work"' EXIT
cd "$work"

pkg() {
    command_name=$1
    shift
    "$tool" "$command_name" root=packages "$@"
}

commit_git() {
    git -C git-provider add .
    git -C git-provider -c user.name=Fixture -c user.email=test@example.org commit -qm fixture
}

advance() {
    for dir in git-provider/first git-provider/second svn-provider/third; do
        echo "{\"version\":\"$1\"}" > "$dir/dq-package.json"
    done
    commit_git
    svn commit -qm fixture svn-provider
}

check_version() {
    grep -Fq "\"version\":\"$2\"" "packages/$1/dq-package.json"
}

git init -q git-provider
svnadmin create repository
svn checkout -q "file://$PWD/repository" svn-provider
mkdir git-provider/first git-provider/second svn-provider/third
echo '{"packages":[{"name":"first"},{"name":"second"}]}' > git-provider/dq-catalog.json
echo '{"packages":[{"name":"third"}]}' > svn-provider/dq-catalog.json
echo '{"version":"1"}' > svn-provider/third/dq-package.json
svn add -q svn-provider/dq-catalog.json svn-provider/third
advance 1

pkg install git="$PWD/git-provider"
pkg install svn="file://$PWD/repository"
advance 2

# Resolve the whole list before updating any provider.
if pkg update pkg=first,missing; then exit 1; fi
check_version first 1

output=$(pkg update 'pkg=first, second,first')
test "$(echo "$output" | grep -c ' updated$')" -eq 1
check_version first 2
check_version second 2
check_version third 1

pkg update
check_version third 2
echo upstream > git-provider/first/incoming
advance 3
echo ' ' >> packages/first/dq-package.json
touch packages/third/untracked
pkg update
check_version first 2
check_version third 2
git -C packages/first restore dq-package.json
unlink packages/third/untracked

pkg update pkg=third
check_version third 3
check_version first 2
# Git must refuse an update that would overwrite an untracked file.
echo local > packages/first/incoming
if pkg update pkg=second; then exit 1; fi
check_version first 2
test "$(cat packages/first/incoming)" = local
unlink packages/first/incoming

echo local > packages/first/untracked
pkg update pkg=second
check_version first 3
test "$(cat packages/first/untracked)" = local
unlink packages/first/untracked
echo 'Provider updates passed'

# Removing one package must keep the checkout usable by the other.
git_checkout=$(dirname "$(readlink packages/first)")
svn_checkout=$(dirname "$(readlink packages/third)")
if pkg remove; then exit 1; fi
if pkg remove pkg=first,missing; then exit 1; fi
check_version first 3
pkg remove pkg=first
test ! -L packages/first
check_version second 3
pkg remove 'pkg=second, third,second'
test ! -L packages/second
test ! -L packages/third
test ! -e "$git_checkout"
test ! -e "$svn_checkout"
test -d git-provider
test -d svn-provider
if pkg remove pkg=second; then exit 1; fi

pkg install git="$PWD/git-provider" codest="$PWD/external"
pkg remove pkg=first,second
test -d external/.git
pkg link local="$PWD/external"
pkg remove pkg=first,second
test -d external/.git
# Reusing a pre-existing checkout under the root must not transfer ownership.
mv external packages/reused
pkg install git="$PWD/git-provider" codest="$PWD/packages/reused"
pkg remove pkg=first,second
test -d packages/reused/.git

pkg install git="$PWD/git-provider" codest="$PWD/packages/managed"
unlink packages/second
ln -s reused/second packages/second
if pkg remove pkg=first,second; then exit 1; fi
test -L packages/first
test "$(readlink packages/second)" = reused/second
unlink packages/second
ln -s managed/second packages/second
ln -s managed/first packages/extra
pkg remove pkg=first,second
check_version extra 3

pkg install git="$PWD/git-provider" codest="$PWD/packages/edited"
echo 'local edits' > packages/first/local.txt
pkg remove pkg=first,second
test -f packages/edited/first/local.txt

pkg install git="$PWD/git-provider" codest="$PWD/packages/ahead"
git -C packages/ahead -c user.name=Fixture -c user.email=test@example.org commit -qm local --allow-empty
pkg remove pkg=first,second
test -d packages/ahead/.git
echo 'Provider removal passed'
