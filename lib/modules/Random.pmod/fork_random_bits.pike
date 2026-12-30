#pike __REAL_VERSION__
/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

int main()
{
#if constant(fork)
  array(string) names = ({ "Random.Fast", "Crypto.Random", "RandomSystem" });
  array(object) generators = ({ Random.Fast(), Crypto.Random,
                                Builtin.RandomSystem() });
  foreach (generators, object g) g->random(2);

  Stdio.File r = Stdio.File();
  Stdio.File w = r->pipe();
  object|zero child = fork();
  string mine = "";
  foreach (generators, object g)
    for (int i = 0; i < 63; i++) mine += (string)g->random(2);

  if (!child) {
    while (sizeof(mine)) {
      int n = w->write(mine);
      if (n <= 0) _exit(1);
      mine = mine[n..];
    }
    _exit(0);
  }

  w->close();
  string theirs = r->read();
  child->wait();
  array(string) wrong = ({});
  if (sizeof(theirs) != sizeof(mine))
    wrong += ({ sprintf("Received %d of %d bits", sizeof(theirs),
                        sizeof(mine)) });
  else
    for (int i = 0; i < sizeof(generators); i++)
      if (theirs[63*i..63*i+62] == mine[63*i..63*i+62])
        wrong += ({ names[i] });

  if (sizeof(wrong))
    werror("Forked random data did not differ: %s.\n", wrong * ", ");
  Tools.Testsuite.report_result(!sizeof(wrong), !!sizeof(wrong));
  return !!sizeof(wrong);
#else
  Tools.Testsuite.report_result(1, 0);
  return 0;
#endif
}
