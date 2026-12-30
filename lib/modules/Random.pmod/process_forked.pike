#pike __REAL_VERSION__
/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

int calls;

class Generator
{
  inherit Builtin.RandomInterface;

  protected void process_forked()
  {
    ::process_forked();
    calls++;
  }
}

int main()
{
#if constant(fork)
  array(object) generators = ({ Generator(), Generator(), Generator() });
  destruct(generators[1]);

  // One draw buffers 64 bits, and uses one of them.
  object deterministic = Random.Deterministic(17);
  deterministic->random(2);

  object drbg = Random.AES128_CTR_DRBG("\0"*32);
  drbg->random(2);

  Stdio.File r = Stdio.File();
  Stdio.File w = r->pipe();
  object|zero child = fork();
  string drbg_data = String.string2hex(drbg->random_string(32));
  string bits = "";
  for (int i = 0; i < 100; i++) bits += (string)deterministic->random(2);

  if (!child) {
    w->write("%d %s %s", calls, bits, drbg_data);
    _exit(0);
  }

  w->close();
  array(string) result = r->read()/" ";
  child->wait();

  int failed;
  if (calls) {
    werror("process_forked() was called in the parent.\n");
    failed++;
  }
  if (sizeof(result) != 3) {
    werror("Wrong result from the child: %O\n", result);
    failed += 3;
  } else {
    if (result[0] != "2") {
      werror("Wrong number of calls of process_forked() in the child: %s\n",
             result[0]);
      failed++;
    }
    if (result[1] != bits) {
      werror("Random.Deterministic differs after a fork.\n");
      failed++;
    }
    if (result[2] == drbg_data) {
      werror("Random.AES128_CTR_DRBG is the same after a fork.\n");
      failed++;
    }
  }
  Tools.Testsuite.report_result(4 - failed, failed);
  return !!failed;
#else
  Tools.Testsuite.report_result(1, 0);
  return 0;
#endif
}
