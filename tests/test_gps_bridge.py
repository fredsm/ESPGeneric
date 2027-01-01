"""Exercise the HTTPS adapter without opening sockets."""
import ssl
import unittest
from unittest.mock import Mock
from simulator.gps_bridge import receive


class BridgeTests(unittest.TestCase):
    def test_transport(self):
        client = Mock()
        response = client.return_value.getresponse.return_value
        response.status = 200
        response.read.return_value = b'{"version":1}'
        self.assertEqual(receive("https://receiver.invalid/fix", "fixture", client), response.read.return_value)
        context = client.call_args.kwargs["context"]
        self.assertTrue(context.check_hostname)
        self.assertEqual(context.verify_mode, ssl.CERT_REQUIRED)
        self.assertEqual(client.call_args.kwargs["timeout"], 2)
        self.assertEqual(client.return_value.request.call_args.kwargs["headers"]["Authorization"], "Bearer fixture")
        response.read.assert_called_once_with(385)
        for status, payload in ((302, b"{}"), (401, b"{}"), (200, b"$"*385), (200, b"")):
            response.status, response.read.return_value = status, payload
            with self.assertRaises(ValueError):
                receive("https://receiver.invalid/fix", "fixture", client)
        response.read.side_effect = TimeoutError()
        with self.assertRaises(TimeoutError):
            receive("https://receiver.invalid/fix", "fixture", client)
        self.assertEqual(client.return_value.close.call_count, 6)

    def test_configuration(self):
        factory = Mock()
        for url in ("http://a/", "https://user@a/", "https://a/?token=test", "https:///"):
            with self.assertRaises(ValueError):
                receive(url, "fixture", factory)
        factory.assert_not_called()
