-- which pager gets used: $PAGER, or else less, or else more, or else none
skip_if(ostype == "Windows")
skip_if(not existsonpath("chmod"))
mtn_setup()

addfile("testfile", "blah blah")
commit()

function check_output(expected)
  check(mtn("ls", "known", "--pager"), 0, true, false)
  check(samelines("stdout", expected))
end

-- a pager which prefixes each line, using nothing but the shell
function fake_pager(name)
  writefile("bin/" .. name, "#!/bin/sh\n" ..
            "while read -r line; do echo \"" .. name .. "$*: $line\"; done\n")
  check({"chmod", "755", "bin/" .. name}, 0, false, false)
end

mkdir("bin")
writefile("bin/sh", "#!/bin/sh\nexec /bin/sh \"$@\"\n")
check({"chmod", "755", "bin/sh"}, 0, false, false)
fake_pager("less")
fake_pager("more")
fake_pager("mypager")
set_env("PATH", test.root .. "/bin")

-- PAGER wins, and can have arguments
set_env("PAGER", "mypager -x")
check_output({"mypager-x: testfile"})

-- these turn paging off
set_env("PAGER", "")
check_output({"testfile"})
set_env("PAGER", "cat")
check_output({"testfile"})

-- without PAGER, take the first one available
unset_env("PAGER")
check_output({"less-FRX: testfile"})
remove("bin/less")
check_output({"more: testfile"})
remove("bin/more")
check_output({"testfile"})

-- LESS gets a default, but the user's value is kept
writefile("bin/mypager", "#!/bin/sh\necho \"LESS=$LESS\"\n" ..
          "while read -r line; do :; done\n")
set_env("PAGER", "mypager")
unset_env("LESS")
check_output({"LESS=FRX"})
set_env("LESS", "-i")
check_output({"LESS=-i"})
