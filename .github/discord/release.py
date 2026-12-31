#!/usr/bin/env python3
"""Posts a release of Ace in the Discord channel #updates.

    release.py release.json              post it; the webhook link comes from DISCORD_UPDATES
    release.py release.json --dry DIR    only write payload.json and the picture to DIR, and check the link if there is one

release.json is a release as GitHub's API gives it, or the event of a published one.
Only the standard library, and the link is never printed.
"""
import base64, json, os, pathlib, re, shutil, subprocess, sys, tempfile, time, urllib.error, urllib.parse, urllib.request, uuid

HERE = pathlib.Path(__file__).resolve().parent
RED = 0xFF2A33
AGENT = "ace-release-post/1.0"
LIMIT = 3500  # Discord takes 4096 in a description and 6000 in all


def notes(body, url):
    """The release notes, as far as Discord can show them."""
    text = (body or "").replace("\r\n", "\n")
    text = re.sub(r"<!--.*?-->", "", text, flags=re.S)
    text = re.sub(r"!\[[^\]]*\]\([^)]*\)|<img\b[^>]*>", "", text)  # pictures
    text = re.sub(r"</?(?:details|summary|p|div|br|sub|sup|kbd)\b[^>]*>", "", text)
    text = re.sub(r"^#{4,6} +(.+)$", r"**\1**", text, flags=re.M)  # Discord knows three sizes
    text = re.sub(r"\n{3,}", "\n\n", text).strip()
    if len(text) <= LIMIT:
        return text
    cut = text[:LIMIT]
    end = max(cut.rfind("\n"), cut.rfind(". ") + 1)
    cut = cut[:end if end > LIMIT // 2 else LIMIT].rstrip()
    if cut.count("```") % 2:
        cut += "\n```"
    return f"{cut}\n\n[The rest is on GitHub]({url})"


def payload(release, picture):
    tag, url = release["tag_name"], release["html_url"]
    name = release.get("name") or tag
    files = [a for a in release.get("assets") or [] if a["name"].lower() == "ace-installer.exe"]
    get = f"[Ace-Installer.exe]({files[0]['browser_download_url']})  ·  " if files else ""
    fields = [{"name": "Get it", "value": f"{get}[Release on GitHub]({url})", "inline": False}]
    main = {"color": RED, "title": name[:250], "url": url, "fields": fields}
    text = notes(release.get("body"), url)
    if text:
        main["description"] = text
    if release.get("prerelease"):
        main["footer"] = {"text": "An early version. Expect bugs."}
    embeds = [main]
    if picture:
        embeds.insert(0, {"color": RED, "image": {"url": "attachment://ace-release.png"}})
    return {"username": "ace", "embeds": embeds, "allowed_mentions": {"parse": []},
            "attachments": [{"id": 0, "filename": "ace-release.png"}] if picture else []}


def draw(tag):
    """The version as a picture, or None: a post without one is better than no post."""
    word = re.sub(r"^v(?=\d)", "", tag)
    word = re.sub(r"[^\w.+-]", "", word)[:12] or "new"
    names = [os.environ.get("CHROME"), "google-chrome", "chromium", "chromium-browser", "chrome"]
    chrome = next((p for p in (shutil.which(n) for n in names if n) if p), None)
    if not chrome:
        print("::warning::No Chrome here, so the post has no picture.")
        return None
    page = f"{(HERE / 'head.html').as_uri()}?" + urllib.parse.urlencode({"w": word, "s": sum(map(ord, word)) % 97 + 1})
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home:
        try:
            out = subprocess.run([chrome, "--headless=new", "--disable-gpu", "--no-first-run", "--allow-file-access-from-files",
                                  f"--user-data-dir={home}", "--virtual-time-budget=5000", "--dump-dom", page],
                                 capture_output=True, timeout=90).stdout.decode("utf-8", "replace")
        except (OSError, subprocess.TimeoutExpired) as e:
            out = type(e).__name__
    found = re.search(r'<pre id="png">data:image/png;base64,([A-Za-z0-9+/=]+)</pre>', out)
    if not found:
        print("::warning::The picture could not be drawn, so the post has none.")
        return None
    return base64.b64decode(found[1])


def dress(link):
    """Gives a new webhook the name and the spade. A post without them is better than no post."""
    head = {"Content-Type": "application/json", "User-Agent": AGENT}
    try:
        with urllib.request.urlopen(urllib.request.Request(link, headers=head), timeout=30) as answer:
            if json.load(answer).get("avatar"):
                print("The webhook works and has its picture.")
                return
        icon = "data:image/png;base64," + base64.b64encode((HERE / "icon.png").read_bytes()).decode()
        ask = urllib.request.Request(link, data=json.dumps({"name": "ace", "avatar": icon}).encode(), method="PATCH", headers=head)
        with urllib.request.urlopen(ask, timeout=30) as answer:
            done = json.load(answer).get("avatar")
        print("The webhook works and got its picture." if done else "::warning::The webhook did not take its picture.")
    except (OSError, ValueError) as e:  # HTTPError is an OSError; its text has no link
        print(f"::warning::The webhook could not be checked ({type(e).__name__} {getattr(e, 'code', '')}).")


def send(link, body, picture):
    edge = uuid.uuid4().hex
    data = (f'--{edge}\r\nContent-Disposition: form-data; name="payload_json"\r\n'
            f"Content-Type: application/json\r\n\r\n{json.dumps(body)}\r\n").encode()
    if picture:
        data += (f'--{edge}\r\nContent-Disposition: form-data; name="files[0]"; filename="ace-release.png"\r\n'
                 "Content-Type: image/png\r\n\r\n").encode() + picture + b"\r\n"
    data += f"--{edge}--\r\n".encode()
    for attempt in range(4):
        ask = urllib.request.Request(link + "?wait=true", data=data, method="POST", headers={
            "Content-Type": f"multipart/form-data; boundary={edge}", "User-Agent": AGENT})
        try:
            with urllib.request.urlopen(ask, timeout=30) as answer:
                return json.load(answer)
        except urllib.error.HTTPError as e:
            if e.code == 429 and attempt < 3:  # only when Discord says it did not take it: never post twice
                try:
                    wait = float(e.headers.get("Retry-After") or 5)
                except ValueError:
                    wait = 5
                time.sleep(min(wait, 60) + 1)
                continue
            hint = " The webhook is gone: make a new one and change the secret DISCORD_UPDATES." if e.code in (401, 404) else ""
            text = e.read().decode("utf-8", "replace").replace(link.rsplit("/", 1)[1], "***")[:500]
            sys.exit(f"::error::Discord said {e.code}.{hint} {text}")
        except OSError as e:
            sys.exit(f"::error::Discord could not be reached ({type(e).__name__}). Look in #updates before you run this again.")


def main():
    args = sys.argv[1:]
    dry = pathlib.Path(args[args.index("--dry") + 1]) if "--dry" in args else None
    release = json.loads(pathlib.Path(args[0]).read_text(encoding="utf-8"))
    release = release.get("release", release)
    link = os.environ.get("DISCORD_UPDATES", "").strip()
    if not dry and release.get("draft"):
        sys.exit("::error::This release is still a draft.")
    if not dry and not link:
        print("::notice::There is no secret DISCORD_UPDATES yet, so nothing was posted.")
        return
    if link:
        found = re.fullmatch(r"https://(?:\w+\.)?discord(?:app)?\.com/api/(?:v\d+/)?webhooks/(\d+)/([\w-]+)", link)
        if not found:
            sys.exit("::error::The secret DISCORD_UPDATES is not a Discord webhook link.")
        link = f"https://discord.com/api/webhooks/{found[1]}/{found[2]}"
        dress(link)
    picture = draw(release["tag_name"])
    body = payload(release, picture)
    if dry:
        dry.mkdir(parents=True, exist_ok=True)
        (dry / "payload.json").write_text(json.dumps(body, indent=1, ensure_ascii=False), encoding="utf-8")
        if picture:
            (dry / "ace-release.png").write_bytes(picture)
        print(f"Nothing posted. {release['tag_name']}: {len(body['embeds'])} embeds, picture {len(picture or b'')} bytes.")
        return
    answer = send(link, body, picture)
    print(f"Posted {release['tag_name']}: {len(answer.get('embeds', []))} embeds.")


if __name__ == "__main__":
    main()
