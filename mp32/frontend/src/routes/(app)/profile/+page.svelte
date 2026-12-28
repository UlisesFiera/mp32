
<script lang="ts">
    const dashboardUrl =
        "/grafana/d/jopb6kw/spn-32cm-monitoring?orgId=1&from=now-5m&to=now&timezone=browser&refresh=15s&kiosk";
</script>

<svelte:head>
    <title>Profile | mp32</title>
</svelte:head>

<section class="mx-auto w-full max-w-full">
    <h1 class="text-2xl font-semibold">Profile</h1>

    <div class="mt-6">
        <h2 class="mb-4 text-xl font-semibold">
            SPN-32CM Monitoring
        </h2>

        <iframe
            src={dashboardUrl}
            title="SPN-32CM Monitoring"
            class="h-[80vh] w-full rounded-lg border-0"
        ></iframe>
    </div>
</section>
