#pike __REAL_VERSION__
#pragma strict_types

//! Implements NIST SP800-90Ar1 pseudo random number generator
//! CTR_DRBG using AES-128.
//!
//! https://csrc.nist.gov/publications/detail/sp/800-90a/rev-1/final
//!
//! After a process fork the generator in the child process is reseeded
//! with @[entropy_underflow()], so the processes generate independent
//! random values.

inherit Builtin.RandomInterface;
inherit Nettle.AES128_CTR_DRBG;

#define SEEDLEN 32 /* keylen + ctrlen */

//! Instantiate a random generator without derivation function, with
//! the given initial entropy and personalization.
protected void create(string(8bit) entropy, void|string(8bit) personalization)
{
  if( personalization )
  {
    if(sizeof([string]personalization)>SEEDLEN)
      error("Personalization longer than seed length (%d)\n", SEEDLEN);
    personalization = sprintf("%-*'\0's", SEEDLEN, [string]personalization);
    entropy ^= [string]personalization;
  }
  reseed(entropy);
}

protected object(.Interface)|zero rnd;

//! This method is called when a reseed is forced, and in the child
//! process after a fork. By default new entropy is gathered from
//! @[Random.System]. Overload to change the default behaviour.
protected void entropy_underflow()
{
  if(!rnd) rnd = .System();
  reseed(rnd->random_string(32));
}

protected void process_forked()
{
  ::process_forked();
  entropy_underflow();
}
