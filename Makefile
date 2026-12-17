.DEFAULT_GOAL	:= all

PYTHON_HOST 	:= $(shell command -v python3.12 2>/dev/null \
					|| command -v python3 2>/dev/null \
					|| command -v python  2>/dev/null \
					|| echo python)
VENV        	:= .venv
VENV_STAMP  	:= $(VENV)/.installed
REQ_FILE    	:= mp32/firmware/bridge/requirements.txt
VENV_PY 		:= $(VENV)/bin/python
FW_IMAGE      	:= mp32-esp-idf
FW_CONTAINER  	:= mp32-dev-fw
FW_DOCKERFILE 	:= mp32/firmware/Dockerfile
FW_CONTEXT    	:= mp32/firmware
BRIDGE_PY     	:= mp32/firmware/bridge/bridge.py
ESPPORT_URL   	:= rfc2217://host.docker.internal:2217?ign_set_control
FW_DOCKER_RUN 	:= docker run --rm -it --name $(FW_CONTAINER) \
	-v "$$PWD/$(FW_CONTEXT):/project" \
	-e "ESPPORT=$(ESPPORT_URL)" \
	--add-host=host.docker.internal:host-gateway \
	$(FW_IMAGE)

$(VENV)/pyvenv.cfg:
	$(PYTHON_HOST) -m venv $(VENV)

$(VENV_STAMP): $(VENV)/pyvenv.cfg $(REQ_FILE)
	$(VENV_PY) -m pip install --upgrade pip
	$(VENV_PY) -m pip install -r $(REQ_FILE)
	touch $(VENV_STAMP)

.PHONY: all run dev-fw dev-fw-shell clean-fw-containers build-fw-image \
			runf runfapi runb migrate rundb logs grafana-check \
			clean-venv clean fclean

all: run

run: migrate
	@echo "Starting SPN32CM infrastructure..."
	docker compose up -d --build
	@echo "Loading testing data..."
	@docker compose exec -T postgres sh -c 'psql -U "$$POSTGRES_USER" -d "$$POSTGRES_DB" -X -v ON_ERROR_STOP=1' < mp32/migrations/test_data/test.sql

fw: $(VENV_STAMP)
	@echo "[Make] Cleaning firmware containers..."
	@$(MAKE) clean-fw-containers
	@echo "[Make] Building firmware Docker image..."
	@$(MAKE) build-fw-image
	@echo "[Make] Launching bridge, building, flashing..."
	@$(VENV_PY) $(BRIDGE_PY) $(FW_DOCKER_RUN) bash /project/build_fw.sh

fw-shell: $(VENV_STAMP)
	$(MAKE) clean-fw-containers
	$(MAKE) build-fw-image
	$(VENV_PY) $(BRIDGE_PY) $(FW_DOCKER_RUN) bash

build-fw-image:
	@docker build -t $(FW_IMAGE) -f $(FW_DOCKERFILE) $(FW_CONTEXT)

runf:
	@echo "Running frontend..."
	docker compose up -d --build frontend

runb:
	@echo "Running backend..."
	@docker compose up -d --build backend

migrate:
	docker compose up -d --wait postgres
	@echo "Applying database migrations..."
	docker compose exec -T postgres sh /migrations/migration.sh

rundb:
	@echo "Destroying the database volume..."
	docker compose down -v
	@$(MAKE) migrate
	@echo "Starting the rest of the stack..."
	docker compose up -d --wait
	@echo "Loading testing data..."
	@docker compose exec -T postgres sh -c 'psql -U "$$POSTGRES_USER" -d "$$POSTGRES_DB" -X -v ON_ERROR_STOP=1' < mp32/migrations/test_data/test.sql

logs:
	@echo "SPN32CM infrastructure logs..."
	docker compose logs

grafana-check:
	@curl -kfsS https://localhost:8443/grafana/api/health

# Rewrite go.mod and go.sum from the imports found in the source.
tidy:
	docker compose run --rm --no-deps backend go mod tidy

# Fail if go.mod or go.sum are not tidy (useful in CI).
tidy-check:
	docker compose run --rm --no-deps backend go mod tidy -diff

clean-venv:
	rm -rf $(VENV)

clean-fw-containers:
	@$(PYTHON_HOST) mp32/firmware/clean_fw_containers.py
	
clean-idf:
	@cd /project/bt_spp_acceptor && idf.py fullclean
  
clean:
	@docker compose down

fclean:
	@docker compose down -v
	@rm -rf $(VENV)