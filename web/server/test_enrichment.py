from .link import validate
import pytest
@pytest.mark.parametrize("data",[{},None,[],{'environment':{},'heating':{}},{'node':None,'environment':{},'heating':{}},{'node':{},'environment':{},'heating':{}}])
def test_status_required(data):
    if isinstance(data,dict) and data.get('node')=={}:validate(data)
    else:
        with pytest.raises(ValueError):validate(data)
