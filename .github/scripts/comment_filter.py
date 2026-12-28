"""Hides comments by strangers that tell people to download and run something, and posts a warning.

Run by .github/workflows/comment-filter.yml. The comment is only read as data, never executed.
A hidden comment can still be opened, and a maintainer can unhide it.
"""
import json
import os
import re
import subprocess
import sys

TRUSTED = {"OWNER", "MEMBER", "COLLABORATOR"}
MAINTAINERS = {"mauricevanmental"}  # a private organisation membership isn't always reported as MEMBER

FETCH = r"\b(irm|iwr|invoke-restmethod|invoke-webrequest|downloadstring|downloadfile|start-bitstransfer|curl|wget)\b"
RULES = [
    ("runs downloaded code", rf"\b(iex|invoke-expression)\b.*{FETCH}|{FETCH}.*\b(iex|invoke-expression)\b"),
    ("runs downloaded code", r"\b(curl|wget)\b[^\n]*\|\s*(sudo\s+)?(ba|z|da)?sh\b"),
    ("runs downloaded code", r"\b(bash|sh|zsh)\b[^\n]*(<\(|\$\()\s*(curl|wget)\b"),
    ("hidden or encoded PowerShell", r"\b(powershell|pwsh)(\.exe)?\b[^\n]*\s-(e|ec|enc\w*|w\w*\s+(hidden|h|1))\s"),
    ("runs downloaded code", r"\bmshta(\.exe)?\s+\S*(https?:|\w\.\w)|\bcertutil\b[^\n]*-urlcache|\bbitsadmin\b[^\n]*/transfer"),
    ("password-protected download", r"https?://\S+\.(zip|rar|7z)\b.*\bpass(word|wd)?\b|\bpass(word|wd)?\b.*https?://\S+\.(zip|rar|7z)\b"),
    ("link to a program", r"https?://(?!github\.com/somewhatpaid/)[^\s)>\]]+/[^\s)>\]]+\.(exe|msi|scr|bat|cmd|ps1|vbs|hta)\b"),
]

WARNING = (
    "⚠️ **A comment here was hidden automatically.** It asked people to download or run something in a way that is "
    "typical of malware. Please don't follow it, also if you got it by email.\n\n"
    "If you already ran it, disconnect that PC from the internet, do a full offline virus scan, and change your "
    "passwords from another device.\n\n"
    "Fruitcase itself is only offered on the [Releases page](https://github.com/SomewhatPaid/Fruitcase/releases). "
    "If the comment was harmless, a maintainer can show it again."
)


def suspicious(body):
    """The reason a comment looks dangerous, or None."""
    text = re.sub(r"[`^\u200b-\u200d\ufeff]", "", body).lower()  # characters used to break up command names
    for reason, pattern in RULES:
        if re.search(pattern, text, re.DOTALL):
            return reason
    return None


def trusted(comment):
    return comment["author_association"] in TRUSTED or comment["user"]["login"].lower() in MAINTAINERS


def gh(*args):
    return subprocess.run(["gh", "api", *args], check=True, capture_output=True, text=True, encoding="utf-8").stdout


def main():
    with open(os.environ["GITHUB_EVENT_PATH"], encoding="utf-8") as f:
        event = json.load(f)
    comment = event["comment"]
    if trusted(comment) or comment["user"]["type"] == "Bot":
        return
    reason = suspicious(comment["body"] or "")
    if reason is None:
        return
    print(f"suspicious ({reason}): {comment['html_url']}")
    node = "id=" + comment["node_id"]
    state = json.loads(gh("graphql", "-f", node, "-f",
                          "query=query($id:ID!){node(id:$id){...on IssueComment{isMinimized}}}"))
    if state["data"]["node"]["isMinimized"]:
        return  # an edit of a comment that is already hidden
    gh("graphql", "-f", node, "-f",
       "query=mutation($id:ID!){minimizeComment(input:{subjectId:$id,classifier:SPAM}){clientMutationId}}")
    gh(f"repos/{os.environ['GITHUB_REPOSITORY']}/issues/{event['issue']['number']}/comments", "-f", "body=" + WARNING)


if __name__ == "__main__":
    sys.exit(main())
