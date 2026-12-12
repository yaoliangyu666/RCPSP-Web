"""Persistence layer for RCPSP Web: SQLAlchemy models + repository helpers.

Run `python -m rcpsp.db.migrate` to create the schema, import the legacy history.json and
index the PSPLIB dataset into the instance registry.
"""
from rcpsp.db import repo
from rcpsp.db.models import Base, Instance, Run, Schedule, Task

__all__ = ['repo', 'Base', 'Run', 'Task', 'Schedule', 'Instance']
