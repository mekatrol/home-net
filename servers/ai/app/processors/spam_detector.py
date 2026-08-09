from pathlib import Path


def process_email(source_path: Path, context: dict[str, str]) -> bool:
    """Placeholder spam detector that allows mail to continue unchanged."""
    # A real detector can set context["spam_detected"] = True or context["is_spam"] = True.
    # Returning False from this processor is also treated as spam by the processor chain.
    # This subprocessor currently only decides whether processing should continue.
    _ = source_path
    _ = context
    return True
