package	main

import (
	"log"
	"time"
	"net/http"

	"github.com/prometheus/client_golang/prometheus/promhttp"
)

func (app *app) runMetrics() error {
	router := http.NewServeMux()

	router.Handle("/metrics", promhttp.Handler())

	server := &http.Server{
		Addr:			":9091",
		Handler:		router,
		ReadTimeout:	5 * time.Second,
		WriteTimeout:	10 * time.Second,
		IdleTimeout: 	30 * time.Second,
	}
	log.Println("Metrics server is up! Addr: 9091")
	return server.ListenAndServe()
}