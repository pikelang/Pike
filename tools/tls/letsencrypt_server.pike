// Standalone HTTPS server using a real Let's Encrypt certificate
// (cert.pem/chain.pem/fullchain.pem/privkey.pem, alongside this
// script), serving on port 443, driven by this project's own
// SSL.pmod TLS implementation.

SSL.Port port;
int requests;

void got_connection(mixed ignored)
{
  SSL.File f = port->accept();
  if (!f) return;

  mixed err = catch {
    f->set_blocking();
    string data = "";
    while (!has_value(data, "\r\n\r\n")) {
      string chunk = f->read(4096, 1);
      if (!chunk || chunk == "") break;
      data += chunk;
    }

    requests++;
    string info = sprintf(
      "version=%s cipher=%s request#%d\n",
      SSL.Constants.fmt_version(f->query_version()),
      SSL.Constants.fmt_cipher_suite(f->query_suite()),
      requests);
    werror("[server] %s", info);

    string body = "Hello from Pike TLS (SSL.pmod)!\n" + info;
    string resp = sprintf(
      "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
      "Content-Length: %d\r\nConnection: close\r\n\r\n%s",
      sizeof(body), body);
    f->write(resp);
    f->close();
  };
  if (err) {
    werror("[server] connection error: %s\n", describe_error(err));
  }
}

int main()
{
  string dir = __DIR__ + "/";

  string cert_pem = Stdio.read_file(dir + "fullchain.pem");
  string key_pem = Stdio.read_file(dir + "privkey.pem");
  if (!cert_pem || !key_pem) {
    werror("Failed to read cert/key files from %s.\n", dir);
    return 1;
  }

  string key_der = Standards.PEM.simple_decode(key_pem);
  object(Crypto.Sign.State)|zero key = Standards.PKCS.parse_private_key(key_der);
  if (!key) {
    werror("Failed to parse private key.\n");
    return 1;
  }

  array(string)|zero certs = Standards.PEM.Messages(cert_pem)->get_certificates();
  if (!certs || !sizeof(certs)) {
    werror("Failed to parse certificate chain.\n");
    return 1;
  }

  SSL.Context ctx = SSL.Context();
  ctx->add_cert(key, certs);
  ctx->extensions[SSL.Constants.EXTENSION_session_ticket] = 1;

  port = SSL.Port();
  port->ctx = ctx;
  if (!port->bind(443, got_connection, "0.0.0.0")) {
    werror("Failed to bind port 443.\n");
    return 1;
  }

  werror("Listening on https://0.0.0.0:443/ (cert: %d in chain, "
         "versions: %s)\n", sizeof(certs),
         map(ctx->supported_versions, SSL.Constants.fmt_version) * ", ");
  return -1;
}
