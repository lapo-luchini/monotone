skip_if(not existsonpath("netstat"))

includecommon("netsync.lua")

-- Heuristic check trying to figure if netstat works. A grsecurity
-- enabled kernel may restrict access to /proc/net, therefore render
-- netstat useless, i.e. it shows no entries.
check({"netstat", "-a", "-n"}, false, true, false)
skip_if(not qgrep("tcp", "stdout") and not readable("/proc/net/tcp"))

mtn_setup()
netsync.setup()

math.randomseed(get_pid())
local port = math.random(1024, 65535)

-- to be called while our server is running
local function check_listening(address)
  check({"netstat", "-a", "-n"}, 0, true, false)
  if ostype == "Darwin" and not qgrep("LISTEN", "stdout") then
    -- netstat of macOS 27 shows no listening sockets, not even that of our
    -- server
    check({"lsof", "-nP", "-iTCP:" .. port, "-sTCP:LISTEN"}, 0, true, false)
  end
  check(qgrep(address .. "[.:]" .. port, "stdout"))
end

-- test with host:port
srv = netsync.start({"--bind", "localhost:" .. port})
check_listening("127[.]0[.]0[.]1")
srv:stop()

-- test with ip:port
srv = netsync.start({"--bind", "127.0.0.1:" .. port})
check_listening("127[.]0[.]0[.]1")
srv:stop()

-- test only with :port
srv = netsync.start({"--bind", ":" .. port})
check_listening("([*]|0[.]0[.]0[.]0)")
srv:stop()

