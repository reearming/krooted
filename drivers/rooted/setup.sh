#!/bin/sh

KERNEL_ROOT=$(pwd)
REPO_OWNER="reearming"
REPO="rooted"


git remote add rooted "https://github.com/$REPO_OWNER/$REPO" || git remote set-url ROOTED "https://github.com/$REPO_OWNER/$REPO"

git fetch my_root "$BRANCH" --depth=1
git checkout -f FETCH_HEAD -- .

grep "obj-\$(CONFIG_ROOTED)   += rooted/" drivers/Makefile > /dev/null || echo "obj-\$(CONFIG_ROOTED)   += rooted/" >> drivers/Makefile
