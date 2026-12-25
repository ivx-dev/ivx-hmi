For the tests here only. The tokens open nothing but a Databroker that a test starts with `key.pub`; the private key was
deleted when they were made. `reader.token` may read six of the eight paths (0.7.1 takes no token with a row 2);
`provider.token` may provide, and `actuate`, which 0.7.1 wants of who carries requests out; `actuate.token` may ask for the
driver's and the passenger's temperature and the driver's fan, and reads nothing.
