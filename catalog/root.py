"""Where Ace's main folder is: the first folder above this file that holds ref/save-garage. So the scripts also run in a copy of catalog/ and hash/."""
import pathlib
ACE = next(p for p in pathlib.Path(__file__).resolve().parents if (p / 'ref/save-garage/engine').is_dir())
