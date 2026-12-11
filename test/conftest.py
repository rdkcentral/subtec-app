#
# If not stated otherwise in this file or this component's LICENSE file the
# following copyright and licenses apply:
#
# Copyright 2021 RDK Management
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
import pytest
from datetime import datetime
from utils import CriticalSubtecError, CINECAV_FONTS_DIR, cinecav_fonts_available

def pytest_collection_modifyitems(config, items):
    """
    Skip tests marked 'cinecav' if the Cinecav fonts are not available
    """
    if cinecav_fonts_available():
        return
    skip_cinecav = pytest.mark.skip(reason=f"Cinecav fonts not found in {CINECAV_FONTS_DIR}")
    for item in items:
        if "cinecav" in item.keywords:
            item.add_marker(skip_cinecav)

# Place any code that needs to be run before every test execution
@pytest.fixture(scope="function", autouse=True)
def pre_req():
    """Log the start timestamp for each test function."""
    print(f"started at {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}")

def pytest_exception_interact(call):
    """
    Called when an exception is raised during test execution.
    We check if it's our critical exception.
    """
    if call.excinfo and isinstance(call.excinfo.value, CriticalSubtecError):
        pytest.exit(reason="Stopping pytest due to critical error", returncode=1)