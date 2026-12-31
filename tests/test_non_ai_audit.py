#!/usr/bin/env python3
"""Static non-AI audit across all source, config, script, and depot files."""

import re
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

SCAN_EXTENSIONS = {
    ".c", ".h", ".cpp", ".hpp",
    ".py", ".sh", ".ps1", ".bat", ".cmd",
    ".json", ".ini", ".cfg", ".toml", ".yaml", ".yml",
    ".txt", ".md",
}

SKIP_DIRS = {".git", "build", "dist", "__pycache__"}
SELF_PATH = Path(__file__).resolve()

# Built via regex word boundaries so legitimate non-AI words
# (like "domain", "terrain", "deterministic") never false-positive while any
# AI/LLM SDK, endpoint, key, local inference server, or model identifier is caught.
FORBIDDEN_PATTERNS = [
    ("AI/LLM HTTP endpoint", re.compile(
        r"(api\.openai\.com|api\.anthropic\.com|generativelanguage\.googleapis\.com|"
        r"api-inference\.huggingface\.co|openrouter\.ai|api\.groq\.com|api\.together\.xyz|"
        r"localhost:11434|127\.0\.0\.1:11434)",
        re.IGNORECASE,
    )),
    ("AI/LLM env/key identifier", re.compile(
        r"\b(OPENAI_API_KEY|ANTHROPIC_API_KEY|GEMINI_API_KEY|GOOGLE_API_KEY|"
        r"HF_TOKEN|HUGGINGFACE_TOKEN|OPENROUTER_API_KEY|GROQ_API_KEY)\b"
    )),
    ("AI/LLM SDK or library", re.compile(
        r"\b(openai|anthropic|google\.generativeai|google\.genai|langchain|"
        r"llama_cpp|llamacpp|ollama|transformers|tiktoken|autogen|crewai|"
        r"cohere|bedrock|vertexai|deepseek|qwen|grok)\b",
        re.IGNORECASE,
    )),
    ("LLM model family identifier", re.compile(
        r"\b(gpt-4|gpt-3\.5|gpt-4o|gpt-5|o1|o3|o4-mini|"
        r"claude-3|claude-4|claude-sonnet|claude-opus|claude-haiku|"
        r"gemini-pro|gemini-1\.5|gemini-2\.0|gemini-2\.5|gemini-3|gemini-flash|"
        r"llama-3|mistral-7b)\b",
        re.IGNORECASE,
    )),
]

HTTP_CLIENT_PATTERNS = [
    ("Unexpected HTTP/network client API", re.compile(
        r"(\b(?:winhttp|wininet|libcurl|InternetOpen|WinHttpOpen)\b|"
        r"urllib\.request|requests\.(?:get|post)\b)",
        re.IGNORECASE,
    )),
]

URL_RE = re.compile(r"https?://", re.IGNORECASE)
NO_URL_DIRS = {"src", "assets", "depot"}
NO_HTTP_CLIENT_DIRS = {"src", "packaging"}


class TestNonAIAudit(unittest.TestCase):
    def test_repository_contains_zero_ai_or_llm_references(self):
        scanned = 0
        violations = []

        for path in sorted(REPO_ROOT.rglob("*")):
            if not path.is_file():
                continue
            if any(part in SKIP_DIRS for part in path.parts):
                continue
            if path.resolve() == SELF_PATH:
                continue
            if path.suffix.lower() not in SCAN_EXTENSIONS:
                continue

            scanned += 1
            text = path.read_text(encoding="utf-8", errors="replace")
            rel = path.relative_to(REPO_ROOT)
            top_dir = rel.parts[0] if len(rel.parts) > 1 else ""

            for label, pat in FORBIDDEN_PATTERNS:
                for m in pat.finditer(text):
                    line_no = text.count("\n", 0, m.start()) + 1
                    violations.append(f"{rel}:{line_no}: {label}: {m.group(0)!r}")

            if top_dir in NO_HTTP_CLIENT_DIRS:
                for label, pat in HTTP_CLIENT_PATTERNS:
                    for m in pat.finditer(text):
                        line_no = text.count("\n", 0, m.start()) + 1
                        violations.append(f"{rel}:{line_no}: {label}: {m.group(0)!r}")

            if top_dir in NO_URL_DIRS:
                for m in URL_RE.finditer(text):
                    line_no = text.count("\n", 0, m.start()) + 1
                    violations.append(f"{rel}:{line_no}: unexpected HTTP/HTTPS URL in {top_dir}/")

        self.assertGreater(scanned, 0, "Expected at least one file to scan")
        self.assertEqual(violations, [], "Non-AI audit violations:\n" + "\n".join(violations))


if __name__ == "__main__":
    unittest.main(verbosity=2)
