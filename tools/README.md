# Host tools

`airtime.py` estimates the ideal radio airtime and a simple duty-cycle lower
bound for a compressed image:

```bash
python3 tools/airtime.py 6000 --sf 7 --bandwidth 125000 --duty-cycle 1
```

The calculation includes START/ACK, DATA, window POLL/ACK, and FINISH/ACK
frames with no loss. It is a planning aid; it does not determine whether a
particular radio configuration is legal in your location.

After joining the receiver's Wi-Fi access point, fetch its newest image with:

```bash
python3 tools/download_latest.py
```

The downloader verifies the JPEG boundary markers and replaces `latest.jpg`
atomically.
