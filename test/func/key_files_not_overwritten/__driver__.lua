mtn_setup()

-- Storing a key must never destroy another one, even if they share the name,
-- or at least the name of the file. Files named the old way, without the hash,
-- get their current name instead, but only when a key is stored.

function genkey(name, ...)
  check(mtn("genkey", name, ...), 0, false, true, "\n\n")
  check(grep("has hash", "stderr"), 0, true)
  local _, _, hash = string.find(readfile("stdout"), "has hash '(%x+)'")
  check(hash ~= nil)
  return hash
end

old = genkey("foobar")
oldfile = "keys/foobar."..old
copy(oldfile, "backup")

-- as written by old versions
function use_old_name(name)
  check(rename(oldfile, name))
end

-- reading does not change anything
use_old_name("keys/foobar")
check(mtn("ls", "keys"), 0, false, false)
addfile("testfile", "foo")
check(mtn("commit", "-bfoo", "-mold", "--key="..old), 0, false, false)
check(samefile("keys/foobar", "backup"))
check(not exists(oldfile))

-- another key with the same name
new = genkey("foobar", "--force-duplicate-key")
check(not exists("keys/foobar"))
check(samefile(oldfile, "backup"))
check(exists("keys/foobar."..new))

-- both can be used
writefile("testfile", "bar")
check(mtn("commit", "-bfoo", "-mold", "--key="..old), 0, false, false)
writefile("testfile", "baz")
check(mtn("commit", "-bfoo", "-mnew", "--key="..new), 0, false, false)

-- the same when importing a key
use_old_name("keys/foobar")
check(rename("keys/foobar."..new, "import"))
check(mtn("read", "import"), 0, false, true)
check(qgrep("renamed key file", "stderr"))
check(not exists("keys/foobar"))
check(samefile(oldfile, "backup"))
check(exists("keys/foobar."..new))

-- both can be dropped, one by one
check(mtn("dropkey", new), 0, false, false)
check(samefile(oldfile, "backup"))
check(not exists("keys/foobar."..new))

-- other names were chosen by the user, even if they look like the old name of
-- the new key ('+' was replaced by '_')
use_old_name("keys/foo_bar")
genkey("foo+bar")
check(samefile("keys/foo_bar", "backup"))
check(not exists(oldfile))
check(rename("keys/foo_bar", oldfile))

-- '+' in the name of the old key
plus = genkey("plus+plus")
check(rename("keys/plus+plus."..plus, "keys/plus_plus"))
genkey("another")
check(not exists("keys/plus_plus"))
check(exists("keys/plus+plus."..plus))

-- a file which has the right name, but holds another key
check(rename(oldfile, "keys/foobar."..new))
check(mtn("read", "import"), 1, false, true)
check(qgrep("not overwriting it", "stderr"))
check(samefile("keys/foobar."..new, "backup"))
remove("keys/foobar."..new)

-- changing the passphrase replaces the file of the same key
copy("backup", "keys/foobar")
check(mtn("passphrase", old), 0, false, false, "secret\nsecret\n")
check(not exists("keys/foobar"))
check(exists(oldfile))
check(not samefile(oldfile, "backup"))
