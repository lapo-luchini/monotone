includecommon("basic_io.lua")
mtn_setup()

-- tester@test.net is an old key with 1024 bits, new ones have 4096
check(mtn("genkey", "foobar"), 0, false, false, "\n\n")

check(mtn("ls", "keys", "--no-colorize"), 0, true, false)
check(qgrep("^[0-9a-f]{40} rsa-4096 foobar$", "stdout"))
check(qgrep("^[0-9a-f]{40} rsa-1024 tester@test.net", "stdout"))

-- only the type is colored, and only for strong keys
check(mtn("ls", "keys", "--colorize"), 0, true, false)
canonicalize("stdout")
local out = readfile("stdout")
check(string.find(out, "%x+ \27%[32m[^ ]*rsa%-4096\27[^ ]* foobar\n") ~= nil)
check(string.find(out, "\27%[32m[^ ]*rsa%-1024") == nil)

-- same for scripts; the new items are the last ones of each stanza
local function check_automate_keys(name, size)
  check(mtn("automate", "keys"), 0, true, false)
  local parsed = parse_basic_io(readfile("stdout"))
  local i = find_basic_io_line(parsed, {name = "given_name", values = name})
  while parsed[i].name ~= "private_location" do i = i + 1 end
  check_basic_io_line(i + 1, parsed[i + 1], "key_type", "rsa", false)
  check_basic_io_line(i + 2, parsed[i + 2], "key_size", size, false)
  check(parsed[i + 3] == nil or parsed[i + 3].name == "hash")
end
check_automate_keys("foobar", "4096")
check_automate_keys("tester@test.net", "1024")

-- a public key which can't be decoded is listed nevertheless; 'read' would
-- refuse it
check(mtn("db", "execute", "INSERT INTO public_keys VALUES ("
          .. "x'0123456789012345678901234567890123456789', 'broken', x'00')"),
      0, false, false)
check(mtn("ls", "keys", "--no-colorize"), 0, true, false)
check(qgrep("^0123456789012345678901234567890123456789 invalid broken$",
            "stdout"))
check(mtn("automate", "keys"), 0, true, false)
local out = readfile("stdout")
check(string.find(out, 'local_name "broken"\n *public_location "database"\n\n') ~= nil
      or string.find(out, 'local_name "broken"\n *public_location "database"\n$') ~= nil)
