# Toolchain (overridable by environment/Yocto)
CC       ?= cc
CPPFLAGS ?= -I./src/include
CFLAGS   ?= -Wall -Wextra -std=c99
LDFLAGS  ?=
LDLIBS   ?=

SRCDIR = src
OBJDIR = obj
BINDIR = bin

# Installation directories (GNU-style)
prefix         ?= /usr
bindir         ?= $(prefix)/bin
libdir         ?= $(prefix)/lib
includedir     ?= $(prefix)/include
DESTDIR        ?=
INSTALL_BINDIR ?= $(bindir)
INSTALL_LIBDIR ?= $(libdir)
INSTALL_INCDIR ?= $(includedir)


# Source files
SERVER_SOURCES  = $(SRCDIR)/srv/server.c $(SRCDIR)/srv/topic_system.c $(SRCDIR)/srv/fsm_handler.c
SERVER_OBJECTS  = $(SERVER_SOURCES:$(SRCDIR)/%.c=$(OBJDIR)/%.o)

CLIENT_SOURCES  = test/test_integration_client.c $(SRCDIR)/srv/topic_system.c
# Handle mixed source directories for client objects
CLIENT_OBJECTS  = $(patsubst $(SRCDIR)/%.c,$(OBJDIR)/%.o,$(filter $(SRCDIR)/%,$(CLIENT_SOURCES))) \
                  $(patsubst test/%.c,$(OBJDIR)/test/%.o,$(filter test/%,$(CLIENT_SOURCES)))

MONITOR_SOURCES = $(SRCDIR)/cli/topic_monitor.c $(SRCDIR)/srv/topic_system.c
MONITOR_OBJECTS = $(MONITOR_SOURCES:$(SRCDIR)/%.c=$(OBJDIR)/%.o)

BUS_LOGGER_SOURCES = $(SRCDIR)/cli/bus_logger.c $(SRCDIR)/srv/topic_system.c
BUS_LOGGER_OBJECTS = $(BUS_LOGGER_SOURCES:$(SRCDIR)/%.c=$(OBJDIR)/%.o)

INTERACTIVE_CLIENT_SOURCES = $(SRCDIR)/cli/interactive_client.c $(SRCDIR)/srv/topic_system.c
INTERACTIVE_CLIENT_OBJECTS = $(INTERACTIVE_CLIENT_SOURCES:$(SRCDIR)/%.c=$(OBJDIR)/%.o)



# ===== High-level targets =====
all: $(BINDIR)/server $(BINDIR)/test_integration_client $(BINDIR)/topic_monitor $(BINDIR)/bus_logger $(BINDIR)/interactive_client

# Convenience targets
test: $(BINDIR)/test_integration_client
	@echo "Integration test client built. Run with: ./$(BINDIR)/test_integration_client <client_id>"

clients: $(BINDIR)/topic_monitor $(BINDIR)/bus_logger $(BINDIR)/interactive_client $(BINDIR)/test_integration_client
	@echo "All client tools built successfully"

# ===== Binaries =====
$(BINDIR)/server: $(SERVER_OBJECTS) | $(BINDIR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BINDIR)/test_integration_client: $(CLIENT_OBJECTS) | $(BINDIR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BINDIR)/topic_monitor: $(MONITOR_OBJECTS) | $(BINDIR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BINDIR)/bus_logger: $(BUS_LOGGER_OBJECTS) | $(BINDIR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BINDIR)/interactive_client: $(INTERACTIVE_CLIENT_OBJECTS) | $(BINDIR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS) -lpthread


# ===== Compilation rules =====

# Normal objects for the executables
$(OBJDIR)/%.o: $(SRCDIR)/%.c | $(OBJDIR)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

# Objects for test directory files
$(OBJDIR)/test/%.o: test/%.c | $(OBJDIR)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

# ===== Directories =====
$(BINDIR) $(OBJDIR):
	mkdir -p $@

# ===== Install / uninstall =====
install: all
	install -d "$(DESTDIR)$(INSTALL_BINDIR)"
	install -m 0755 "$(BINDIR)/server"        "$(DESTDIR)$(INSTALL_BINDIR)/"
	install -m 0755 "$(BINDIR)/test_integration_client"   "$(DESTDIR)$(INSTALL_BINDIR)/"
	install -m 0755 "$(BINDIR)/topic_monitor" "$(DESTDIR)$(INSTALL_BINDIR)/"
	install -m 0755 "$(BINDIR)/bus_logger"    "$(DESTDIR)$(INSTALL_BINDIR)/"
	install -m 0755 "$(BINDIR)/interactive_client" "$(DESTDIR)$(INSTALL_BINDIR)/"
	install -m 0644 "topics.conf"             "$(DESTDIR)$(INSTALL_BINDIR)/"

uninstall:
	rm -f "$(DESTDIR)$(INSTALL_BINDIR)/server" \
	      "$(DESTDIR)$(INSTALL_BINDIR)/test_integration_client" \
	      "$(DESTDIR)$(INSTALL_BINDIR)/topic_monitor" \
	      "$(DESTDIR)$(INSTALL_BINDIR)/bus_logger" \
	      "$(DESTDIR)$(INSTALL_BINDIR)/interactive_client" \
	      "$(DESTDIR)$(INSTALL_BINDIR)/topics.conf"

# Clean only generated artifacts
clean:
	rm -rf $(OBJDIR) $(BINDIR) build/

.PHONY: all clean install uninstall test clients
