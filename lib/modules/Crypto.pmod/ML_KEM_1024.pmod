#pike __REAL_VERSION__
#pragma strict_types
#require constant(Nettle.ML_KEM_1024)

//! The ML-KEM-1024 key encapsulation mechanism (FIPS 203).
//!
//! @example
//! @code
//!   // The receiver generates a key pair, and sends the public key.
//!   Crypto.ML_KEM_1024.State receiver = Crypto.ML_KEM_1024()->generate_key();
//!   string(8bit) public_key = receiver->get_public_key();
//!
//!   // The sender gets a shared secret, and sends the ciphertext.
//!   [string(8bit) secret, string(8bit) ciphertext] =
//!     Crypto.ML_KEM_1024()->set_public_key(public_key)->encapsulate();
//!
//!   // The receiver gets the same shared secret.
//!   receiver->decapsulate(ciphertext) == secret;
//! @endcode

//! An ML-KEM-1024 key pair, or public key.
class State {
  //! @decl inherit Nettle.ML_KEM_1024
  inherit Nettle.ML_KEM_1024;

  //! Generates a key pair from @[seed], or from @[random_string()]
  //! if no seed is given.
  //!
  //! @seealso
  //!   @[Nettle.ML_KEM_1024()->generate_key()]
  this_program generate_key(string(8bit)|void seed)
  {
    return [object(this_program)]
      ::generate_key(seed || random_string([int(0..)]seed_size));
  }

  //! Generates a shared secret and its ciphertext, using random bytes
  //! from @[rnd], by default @[random_string()].
  //!
  //! @seealso
  //!   @[Nettle.ML_KEM_1024()->encapsulate()]
  array(string(8bit)) encapsulate(function(int(0..):string(8bit))|void rnd)
  {
    return ::encapsulate(rnd || random_string);
  }
}

//! Calling `() returns a new @[State] object.
protected __factory__ State `()()
{
  return State();
}
