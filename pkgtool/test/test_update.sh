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
test "$(echo "$output" | grep -c ': updated$')" -eq 1
check_version first 2
check_version second 2
check_version third 1

pkg update
check_version third 2
advance 3
touch packages/first/untracked packages/third/untracked
pkg update
check_version first 2
check_version third 2
unlink packages/first/untracked
unlink packages/third/untracked

pkg update pkg=third
check_version third 3
check_version first 2
pkg update pkg=second
check_version first 3
echo 'Provider updates passed'
