import re
from pathlib import Path
from collections import Counter, deque
import datetime
import struct
import base64
import random
import statistics
import urllib.parse
import requests
import numpy as np
import itertools
import functools
import argparse
import tkinter as tk
import tkinter.ttk as ttk
import colorsys
import fnmatch
import textwrap
import shlex

print("shlex:", shlex.join(['echo', 'a b']))

print("colorsys:", colorsys.rgb_to_hsv(0.2, 0.4, 0.4))
print("fnmatch:", fnmatch.filter(['log.txt', 'image.png'], '*.txt'))
print("textwrap:", textwrap.fill('shared C99 text', 10))

print("re:", re.findall(r"\d+", "port 8080 and 443"))
p = Path("/var/log") / "ziran" / "server.log"
print("pathlib:", str(p), p.stem, p.suffix)

q = deque([1, 2, 3], maxlen=3)
q.append(4)
print("collections:", list(q), Counter("ziran").most_common(2))

dt = datetime.datetime(2026, 12, 14, 12, 0, 0) + datetime.timedelta(hours=3)
print("datetime:", dt.isoformat())

blob = struct.pack(">HI", 7, 1024)
print("struct+base64:", base64.b64encode(blob).decode(), struct.unpack(">HI", blob))

random.seed(42)
print("random+stats:", round(statistics.mean([2, 4, 6, 8]), 2), random.randint(1, 100))

req = requests.Request("GET", "https://ziran-lang.org/api", params={"q": "c99"}).prepare()
print("requests+url:", req.url, urllib.parse.parse_qs("a=1&a=2")["a"])

a = np.array([[1.0, 2.0], [3.0, 4.0]])
b = np.array([[2.0, 0.0], [1.0, 2.0]])
print("numpy:", (a @ b).tolist(), round(np.linalg.det(a), 6))

print("itertools+functools:", list(itertools.combinations([1, 2, 3], 2)),
      functools.reduce(lambda x, y: x + y, [1, 2, 3, 4]))

ap = argparse.ArgumentParser(prog="demo")
ap.add_argument("target")
ap.add_argument("-n", "--count", type=int, default=1)
ns = ap.parse_args(["build", "--count", "3"])
print("argparse:", ns.target, ns.count)

root = tk.Tk()
root.title("Ziran Tk")
status = tk.StringVar(root, value="ready")
btn = ttk.Button(root, text="Build")
btn.pack()
cv = tk.Canvas(root, width=160, height=80)
rect = cv.create_rectangle(10, 10, 90, 50, fill="teal")
root.update_idletasks()
print("tkinter:", root.title(), status.get(), btn.cget("text"), cv.type(rect))
root.destroy()
