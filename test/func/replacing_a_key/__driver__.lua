includecommon("netsync.lua")
mtn_setup()

-- Moving from an old key to a stronger one with the same name, as described
-- in the manual. tester@test.net has 1024 bits, new keys have 4096.

name = "tester@test.net"

function own_hash(size)
  check(nokey_mtn("ls", "keys", name), 0, true, false)
  local _, _, hash = string.find(readfile("stdout"), "(%x+) rsa%-" .. size)
  check(hash ~= nil)
  return hash
end

function signed_by(hash)
  check(nokey_mtn("automate", "certs", base_revision()), 0, true, false)
  return qgrep("key \\[" .. hash .. "\\]", "stdout")
end

function forget_key()
  local options = readfile("_MTN/options")
  options = string.gsub(options, "\n *key \"[^\n]*", "")
  writefile("_MTN/options", options)
end

addfile("testfile", "one")
commit("testbranch")
old = own_hash("1024")
check(signed_by(old))
netsync.setup()

-- the server only lets the old key write
mkdir("server")
writefile("server/read-permissions", 'pattern "*"\nallow "*"\n')
writefile("server/write-permissions", old .. "\n")

-- genkey shows both keys
check(nokey_mtn("genkey", name, "--force-duplicate-key"), 0, false, true, "\n\n")
check(qgrep("you have 2 keys named", "stderr"))
new = own_hash("4096")

check(nokey_mtn("genkey", name), 1, false, true)

-- the new one is used by name, and by default
writefile("testfile", "two")
check(nokey_mtn("commit", "-m2", "--key=" .. name), 0, false, true)
check(qgrep("using key " .. new, "stderr"))
check(signed_by(new))
check(not signed_by(old))

forget_key()
writefile("testfile", "three")
check(nokey_mtn("commit", "-m3"), 0, false, true)
check(qgrep("using key " .. new, "stderr"))
check(signed_by(new))

-- it is still possible to use the old one
writefile("testfile", "four")
check(nokey_mtn("commit", "-m4", "--key=" .. old), 0, false, false)
check(signed_by(old))
-- it is remembered, until the name is specified again
check(qgrep(old, "_MTN/options"))
writefile("testfile", "four again")
check(nokey_mtn("commit", "-m4", "--key=" .. name), 0, false, false)
check(signed_by(new))
check(not qgrep(old, "_MTN/options"))

-- pushing requires the old key first, which also transfers the new one
srv = netsync.start({"--confdir=server"}, 2, true)
function push(res, ...)
  check(nokey_mtn("push", srv.address, "testbranch", ...), res, false, false)
end
push(1)
push(0, "--key=" .. old)
-- pushing does not make the workspace remember the old key
check(not qgrep(old, "_MTN/options"))
srv:stop()
check(mtn2("ls", "keys"), 0, true, false)
check(qgrep(new, "stdout"))

writefile("server/write-permissions", new .. "\n")
srv = netsync.start({"--confdir=server"}, 2, true)
writefile("testfile", "five")
check(nokey_mtn("commit", "-m5"), 0, false, false)
push(0)
rev = base_revision()
srv:stop()
check(mtn2("automate", "get_revision", rev), 0, false, false)

-- commands which modify or export a key need the hash
for _, cmd in pairs({"dropkey", "passphrase", "pubkey", "privkey"}) do
  check(nokey_mtn(cmd, name), 1, false, true)
  check(qgrep("you have 2 keys named", "stderr"))
  check(qgrep(old .. " rsa-1024", "stderr"))
  check(qgrep(new .. " rsa-4096", "stderr"))
end

-- with keys of the same size, there is no strongest one
check(nokey_mtn("genkey", name, "--force-duplicate-key"), 0, false, true, "\n\n")
check(qgrep("you have 3 keys named", "stderr"))
check(qgrep(old .. " rsa-1024", "stderr"))
check(qgrep(new .. " rsa-4096", "stderr"))
writefile("testfile", "six")
check(nokey_mtn("commit", "-m6", "--key=" .. name), 1, false, true)
check(qgrep("specify one by its hash", "stderr"))
forget_key()
check(nokey_mtn("commit", "-m6"), 1, false, true)
check(qgrep("multiple private keys", "stderr"))

-- a stronger key of somebody else is never picked
check(nokey_mtn("dropkey", new), 0, false, false)
newest = own_hash("4096")
check(rename("keys/" .. name .. "." .. newest, "theirs"))
check(nokey_mtn("ls", "keys", name), 0, true, false)
check(qgrep(newest, "stdout"))
check(nokey_mtn("commit", "-m6", "--key=" .. name), 0, false, false)
check(signed_by(old))
